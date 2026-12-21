#include "FractureSolver.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
    using Point=PhysObject::Point;
    float norm(Point v) { return std::hypot(v.x,v.y); }
    double cross(Point a,Point b) { return double(a.x)*b.y-double(a.y)*b.x; }
    constexpr float degree=std::numbers::pi_v<float>/180.f;
    Point directionOf(float angle) { return {std::cos(angle),std::sin(angle)}; }

    // Only snap along the contacted exterior edge. A vertex on the other side
    // of a thin wall (or on a previous crack) is not a valid replacement.
    Point contactOrigin(const PhysObject& body,Point p)
    {
        // Bound the correction even if the configured fragment limit is large.
        const auto& cfg=Game::config;
        const double area=body.body && body.destructible ? cfg.minFragmentArea : cfg.minTriangleArea;
        float nearest=std::clamp(float(std::sqrt(2*area)),1.5f,6.f);
        Point result=p;
        for (std::size_t i=0;i<body.size();++i)
        {
            const auto& t=body.triangle(i);
            for (std::size_t e=0;e<3;++e)
            {
                if (body.neighbors(i)[e] || t.cracked(e) || !t.onEdge(e,p,.001)) continue;
                for (auto v:{e,(e+1)%3})
                {
                    const auto corner=t.vertices()[v].position;
                    const float distance=norm(corner-p);
                    if (distance<nearest) { nearest=distance; result=corner; }
                }
            }
        }
        return result;
    }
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

    // Filter the contact patch before normalizing weights. In particular a
    // missing side sample must not consume any of the impact's energy.
    std::vector<Sample> contacts;
    float total=0, smallest=INFINITY;
    for (auto sample:samples)
    {
        if (!(sample.weight>0) || !std::isfinite(sample.weight)) return;
        const float length=norm(sample.direction);
        if (!std::isfinite(length) || length<=0 || !std::isfinite(norm(sample.position))) continue;
        // A contact manifold can lie slightly outside one participant.
        // Recover only a nearby entry in the incoming direction.
        if (!body.hitTest(sample.position))
        {
            const Point end=sample.position+sample.direction*(.5f/length);
            const auto spans=body.clippedStroke(sample.position,end);
            if (!spans.empty()) sample.position=spans.front().from;
        }
        const auto snapped=contactOrigin(body,sample.position);
        // Straight cuts cannot turn away from a boundary after snapping.
        if ((mat.alpha>0 && mat.fractureAngle>0) ||
            trace(body,snapped,snapped+sample.direction/length).end!=snapped)
            sample.position=snapped;
        if (!body.hitTest(sample.position) &&
            !body.hitTest(sample.position+sample.direction*(.002f/length))) continue;
        contacts.push_back(sample);
        total+=sample.weight;
        smallest=std::min(smallest,sample.weight);
    }
    if (contacts.empty() || !std::isfinite(total)) return;
    if (energy*smallest/total<threshold())
    {
        contacts.resize(1);
        total=contacts.front().weight;
    }
    // Process the primary ray of every sample before its side rays.
    std::size_t primaryCount=0;
    for (const auto& sample:contacts)
    {
        const auto first=pending.size();
        startFan(body,sample,energy*(sample.weight/total));
        std::rotate(pending.begin()+primaryCount,pending.begin()+first,pending.begin()+first+1);
        ++primaryCount;
    }
    for (auto& tip:pending) tip.initial=true;
}

void FractureSolver::startFan(const PhysObject& body,const Sample& sample,float energy)
{
    const Point start=sample.position;
    normal=std::atan2(sample.direction.y,sample.direction.x);
    if (mat.alpha==0 || mat.fractureAngle==0)
    {
        enqueue(start,normal,normal,energy,0);
        return;
    }

    // Find a continuous sector inside the mesh, including on rotated fragments.
    // Probe a short useful run, not just the first point beyond the boundary.
    const auto inside=[&](float angle) {
        const Point dir=directionOf(angle);
        if (!body.hitTest(start+dir*.05f)) return false;
        const auto segment=trace(body,start,start+dir*6.f);
        return segment.event!=Event::Stop || norm(segment.end-start)>=5.99f;
    };
    constexpr float increment=3*degree;
    float axis=normal;
    if (!inside(axis))
    {
        bool found=false;
        for (int i=1;i<=30 && !found;++i)
            for (float sign:{-1.f,1.f})
                if (inside(normal+sign*i*increment))
                {
                    axis=normal+sign*i*increment;
                    found=true;
                    break;
                }
        // A thin fragment can still be cut through in less than six pixels.
        if (!found) { enqueue(start,normal,normal,energy,0); return; }
    }
    const auto limit=[&](float sign) {
        float angle=axis;
        while (std::abs(angle+sign*increment-normal)<=90*degree && inside(angle+sign*increment))
            angle+=sign*increment;
        return angle;
    };
    const float lo=limit(-1),hi=limit(1);
    const auto jitter=std::uniform_real_distribution<float>(-1,1)(rng)*mat.alpha*.0018f;
    const float center=std::clamp(normal+jitter,std::lerp(lo,hi,.25f),std::lerp(lo,hi,.75f));
    const float left=std::min(mat.fractureAngle*degree,.8f*(center-lo));
    const float right=std::min(mat.fractureAngle*degree,.8f*(hi-center));

    // Reserve enough for the principal crack to grow before adding side rays.
    // At high energies the material's requested central fraction takes over.
    const float reserve=std::max(2*threshold(),24*costPerPixel(center));
    const float primary=std::min(energy,std::max(reserve,energy*mat.centralEnergyShare));
    const float sideBudget=energy-primary;
    int sides=2+int(std::round(4*mat.hardness));
    const float minimum=std::max(threshold(),6*costPerPixel(normal));
    sides=int(std::min(float(sides),sideBudget/minimum));
    std::vector<float> angles;
    for (int sign:{-1,1})
    {
        const float span=sign<0?left:right;
        const bool wider=sign<0?left>right:right>=left;
        const int count=std::min((sides+int(wider))/2,int(span/(5*degree)));
        for (int i=1;i<=count;++i)
        {
            const float a=center+sign*span*i/count;
            if (inside(a)) angles.push_back(a);
        }
    }

    // Normalize after clipping the fan. Do not lose a share to empty space.
    const float side=sides ? sideBudget/sides : 0;
    const float scale=angles.empty() ? 1.f : energy/(primary+side*angles.size());
    enqueue(start,center,center,angles.empty()?energy:primary*scale,0);
    for (float a:angles) enqueue(start,a,a,side*scale,0);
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
    auto result=segment.end==tip.start ? PhysObject::SplitResult{} : body.split(tip.start,segment.end);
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
    // An initial cut ending just beside an internal edge can leave a sliver.
    // Retry a shorter segment on the same ray without lowering mesh limits.
    if (result.status==Status::TooSmall && tip.initial && segment.event==Event::Travel)
    {
        segment.end=tip.start+(segment.end-tip.start)*.75f;
        result=body.split(tip.start,segment.end);
    }
    if (result.status!=Status::Cut)
    {
        // An earlier cut can change the mesh after the fan was planned.
        // Return a rejected start's unused energy only to this impact's live tips.
        if (tip.initial && !pending.empty())
        {
            const float available=remaining();
            for (auto& other:pending)
            {
                other.energy+=tip.energy*(other.energy/available);
                if (mat.alpha==0)
                {
                    normal=other.normal;
                    other.length=other.energy/costPerPixel(other.angle);
                }
            }
        }
        return result;
    }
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
