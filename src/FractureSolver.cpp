#include "FractureSolver.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
    using Point=PhysObject::Point;
    float norm(Point v) { return std::hypot(v.x,v.y); }
    double cross(Point a,Point b) { return double(a.x)*b.y-double(a.y)*b.x; }
}

void FractureSolver::begin(const PhysObject& body, Impact impact, FractureMaterial material, unsigned seed)
{
    pending.clear();
    mat=material;
    cuts=0;
    rng.seed(seed);
    const float d=norm(impact.direction);
    if (!std::isfinite(d) || d==0 || !std::isfinite(impact.energy) || impact.energy<threshold()) return;
    Point start=impact.origin;
    const auto face = body.hitTest(start);
    bool interior = face.has_value();
    if (!face)
    {
        const auto spans=body.clippedStroke(start,start+impact.direction);
        if (spans.empty()) return;
        start=spans.front().from; // travel in air is free
    }
    else
    {
        for (std::size_t edge=0; edge<3; ++edge)
            if (!body.neighbors(*face)[edge] && body.triangle(*face).onEdge(edge,start,0.00025))
                interior=false;
    }
    const float heading = std::atan2(impact.direction.y,impact.direction.x);
    normal=heading;
    // A surface hit can radiate in several directions. An edge entry follows the drag.
    const float radial = mat.hardness * (1.f - mat.strength);
    int rays = 1;
    if (interior && mat.alpha > 0 && radial > 0.1f && impact.energy >= 120.f)
    {
        rays = 2 + int(std::round(6.f * radial));
        while (rays > 1 && impact.energy < rays * 1.8f * threshold()) --rays;
    }
    const float primary = rays == 1 ? impact.energy :
        impact.energy * (0.25f + 0.75f / rays);
    enqueue(start, heading, heading, primary, 0);
    for (int i=1; i<rays; ++i)
    {
        const float offset = std::uniform_real_distribution<float>(-0.2f,0.2f)(rng);
        const float angle = heading + (i + offset) * 2.f * std::numbers::pi_v<float> / rays;
        enqueue(start, angle, angle, (impact.energy - primary) / (rays-1), 0);
    }
}

void FractureSolver::beginContact(const PhysObject& body, std::span<const Sample> samples, float energy, unsigned seed)
{
    pending.clear();
    cuts=0;
    mat=body.material();
    rng.seed(seed);
    if (samples.empty() || !std::isfinite(energy) || energy<threshold()) return;

    // Weak impacts only open the central crack. Never multiply energy by sample count.
    float total=0;
    float smallest=samples.front().weight;
    for (const auto& sample : samples)
    {
        if (!(sample.weight>0) || !std::isfinite(sample.weight)) return;
        total+=sample.weight;
        smallest=std::min(smallest,sample.weight);
    }
    const bool centralOnly=energy*smallest/total<threshold();
    std::uniform_real_distribution<float> jitter(-1.f,1.f);
    for (const auto& sample : samples)
    {
        const float share=centralOnly ? energy : energy*sample.weight/total;
        normal=std::atan2(sample.direction.y,sample.direction.x);
        const float angle=normal+jitter(rng)*mat.alpha*.0018f;
        const float center=share*mat.centralEnergyShare;
        const float side=(share-center)*.5f;
        if (mat.normalResistance>0 && mat.fractureAngle>0 && mat.alpha>0 &&
            std::min(center,side)>=std::max(2*threshold(),20.f))
        {
            enqueue(sample.position,angle,angle,center,0);
            for (float sign:{-1.f,1.f})
            {
                const float axis=normal+sign*std::clamp(mat.fractureAngle+jitter(rng)*3,1.f,89.f)
                    *std::numbers::pi_v<float>/180;
                enqueue(sample.position,axis,axis,side,0);
            }
        }
        else enqueue(sample.position,angle,angle,share,0);
        if (centralOnly) break;
    }
}

float FractureSolver::remaining() const
{
    float sum=0;
    for (const auto& tip:pending) sum+=tip.energy;
    return sum;
}

// A seam appears twice. Resolve all incident edges as one event, with
// outside boundaries and overlaps taking priority over transmission.
FractureSolver::Segment FractureSolver::trace(const PhysObject& body,Point start,Point end) const
{
    constexpr double eps=.00025;
    const Point ray=end-start;
    const double length=norm(ray);
    if (length<=eps) return {start,Event::Stop};
    double best=length;
    Segment result{end,Event::Travel};
    const double minimum=std::sin(Game::config.minCrossingAngle*std::numbers::pi/180.);
    for (std::size_t i=0;i<body.size();++i)
    {
        const auto& triangle=body.triangle(i);
        const auto& v=triangle.vertices();
        for (std::size_t e=0;e<3;++e)
        {
            if (body.neighbors(i)[e]) continue;
            const auto a=v[e].position,b=v[(e+1)%3].position,edge=b-a;
            const double span=norm(edge);
            if (span<=0) continue;
            const double det=cross(ray,edge);
            const double sine=std::min(1.,std::abs(det)/(length*span));
            if (sine<1e-6)
            {
                if (std::abs(cross(a-start,ray))>eps*length) continue;
                auto along=[&](Point p){
                    return (double(p.x-start.x)*ray.x+double(p.y-start.y)*ray.y)/length;
                };
                const double x=along(a),y=along(b);
                if (std::max(x,y)<=eps || std::min(x,y)>best+eps) continue;
                if (std::min(x,y)<=eps) return {start,Event::Stop};
                best=std::min(x,y);
                result={x<y?a:b,Event::Stop};
                continue;
            }
            const double dist=length*cross(a-start,edge)/det;
            const double u=cross(a-start,ray)/det;
            if (dist<=eps || dist>best+eps || u*span< -eps || (u-1)*span>eps) continue;
            const Point point=u*span<=eps?a:(1-u)*span<=eps?b:a+edge*float(u);
            const auto event=triangle.cracked(e) && Game::config.allowCrackCrossing &&
                sine+1e-7>=minimum ? Event::Crossing : Event::Stop;
            if (std::abs(dist-best)<=eps && result.event!=Event::Travel)
            {
                if (result.event==Event::Stop) continue;
                if (event==Event::Crossing && result.sine<=sine) continue;
            }
            best=dist;
            result={point,event,float(sine)};
        }
    }
    return result;
}

void FractureSolver::crossCrack(const Segment& segment,const Tip& tip)
{
    if (tip.crossings>=Game::config.maxCrossingsPerBranch) return;
    normal=tip.normal;
    const float distance=norm(segment.end-tip.start);
    const float left=(tip.energy-distance*costPerPixel(tip.angle))*
        std::pow(mat.retention,distance/64.f);
    const auto& cfg=Game::config;
    const float transmission=std::lerp(cfg.crossingMinTransmission,
        cfg.crossingMaxTransmission,segment.sine*segment.sine);
    const float energy=std::max(0.f,left-cfg.crossingEnergyCost)*transmission;
    if (energy<threshold()) return;
    // Keep both outgoing rays on the far side. A zero spread is deterministic.
    const float margin=std::asin(segment.sine)*.45f;
    const float spread=std::min(margin,mat.alpha*std::numbers::pi_v<float>/180);
    const float bend=std::min(spread*.4f,cfg.crossingDeflection*std::numbers::pi_v<float>/180);
    std::uniform_real_distribution<float> unit(0.f,1.f);
    const float turn=bend>0 ? (2*unit(rng)-1)*bend : 0.f;
    const float available=energy-mat.branchLoss;
    if (spread>.1f && available>=4*threshold() && unit(rng)<cfg.crossingBranchChance)
    {
        const float side=turn>0 ? -spread : spread;
        enqueue(segment.end,tip.angle+turn,tip.axis+turn,.75f*available,tip.age+1);
        enqueue(segment.end,tip.angle+side,tip.angle+side,.25f*available,0);
    }
    else enqueue(segment.end,tip.angle+turn,tip.axis+turn,energy,tip.age+1);
}

FractureSolver::Segment FractureSolver::nextSegment(const PhysObject& body) const
{
    const auto& tip=pending.front();
    const Point direction(std::cos(tip.angle),std::sin(tip.angle));
    if (tip.crossings && !body.hitTest(tip.start+direction*std::min(.001f,tip.length*.5f)))
        return {tip.start,Event::Stop};
    const Point delta=direction*tip.length;
    return trace(body,tip.start,tip.start+delta);
}

std::optional<PhysObject::Stroke> FractureSolver::preview(const PhysObject& body) const
{
    if (!active()) return {};
    return PhysObject::Stroke{pending.front().start,nextSegment(body).end};
}

void FractureSolver::enqueue(Point start, float angle, float axis, float energy, unsigned age)
{
    // Sample once so repeated preview calls cannot change the next cut.
    const float affordable = energy / costPerPixel(angle);
    const float stride = (17.f + 9.f * mat.hardness) * (1.2f - 0.45f * mat.strength);
    const float length = mat.alpha == 0 ? affordable :
        std::min(affordable, stride * std::uniform_real_distribution<float>(0.72f, 1.28f)(rng));
    pending.push_back({start, angle, axis, energy, length, age, normal});
}

void FractureSolver::branch(Point end,const Tip& tip)
{
    // Procedural energy units. Retention is measured over 64 world pixels.
    normal=tip.normal;
    const float distance = norm(end - tip.start);
    float pool = (tip.energy - distance * costPerPixel(tip.angle)) * std::pow(mat.retention, distance / 64.f);
    const float minimum = std::max(threshold(), 6.f * costPerPixel(tip.angle));
    if (pool < minimum || mat.alpha == 0) return;

    std::uniform_real_distribution<float> unit(0.f, 1.f);
    const float spread = mat.alpha * std::numbers::pi_v<float> / 180.f;
    const float bend = spread * (0.08f + 0.24f * (1.f - mat.hardness));
    // Pull back towards this branch's axis to prevent random turns from spiralling.
    const float heading = std::lerp(tip.angle, tip.axis, 0.48f) + (2.f * unit(rng) - 1.f) * bend;
    const float chance = 0.18f + 0.22f * (1.f - mat.strength);
    const bool fork = ((cuts == 1 && unit(rng) < 0.35f) || (tip.age >= 2 && unit(rng) < chance))
        && pool - mat.branchLoss >= 4.f * minimum;
    if (!fork)
    {
        enqueue(end, heading, tip.axis, pool, tip.age + 1);
        return;
    }

    pool -= mat.branchLoss;
    const float side = pool * (0.25f + 0.10f * unit(rng));
    const float sign = unit(rng) < 0.5f ? -1.f : 1.f;
    const float angle = tip.angle + sign * spread * (0.50f + 0.5f * unit(rng));
    enqueue(end, heading, tip.axis, pool - side, 0);
    enqueue(end, angle, angle, side, 0);
}

PhysObject::SplitResult FractureSolver::step(PhysObject& body)
{
    return advance(body,false);
}

PhysObject::SplitResult FractureSolver::advance(PhysObject& body, bool managed)
{
    using Status=PhysObject::SplitResult::Status;
    if (!active()) return {};
    const Tip tip=pending.front();
    auto segment=nextSegment(body);
    pending.pop_front();
    if (segment.end==tip.start) return {};
    auto result=body.split(tip.start,segment.end);
    if (result.status==Status::TooSmall)
    {
        // Retry once at the closest existing vertex within a small local radius.
        Point snap=segment.end;
        float radius=std::min(0.25f*norm(segment.end-tip.start),
            std::max(1.f,float(std::sqrt(Game::config.minTriangleArea*2))));
        const auto spans=body.clippedStroke(tip.start,segment.end);
        for (std::size_t i=0;i<body.size();++i)
            for (const auto& v:body.triangle(i).vertices())
            {
                if (v.position==tip.start) continue;
                for (const auto& span:spans)
                {
                    const float d=norm(v.position-span.to);
                    if (d>0 && d<radius) { radius=d; snap=v.position; }
                }
            }
        if (snap!=segment.end)
        {
            const auto previous=segment.event;
            segment=trace(body,tip.start,snap);
            if (previous==Event::Stop || (previous==Event::Crossing && segment.event==Event::Travel))
                segment.event=Event::Stop;
            result=body.split(tip.start,segment.end);
        }
    }
    if (result.status!=Status::Cut) return result;
    ++cuts;
    if (cuts>=512 || (!managed && !result.detached.empty())) pending.clear();
    else if (segment.event==Event::Crossing || (segment.event==Event::Travel && result.detached.empty()))
    {
        const auto first=pending.size();
        const bool crossing=segment.event==Event::Crossing;
        if (crossing) crossCrack(segment,tip);
        else branch(segment.end,tip);
        for (auto i=first;i<pending.size();++i)
        {
            pending[i].crossings=tip.crossings+unsigned(crossing);
            if (managed) pending[i].owner=&body;
        }
    }
    return result;
}
