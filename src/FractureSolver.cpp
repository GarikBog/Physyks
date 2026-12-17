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
        const float angle=std::atan2(sample.direction.y,sample.direction.x)
            + jitter(rng)*mat.alpha*0.0018f;
        enqueue(sample.position, angle, angle, share, 0);
        if (centralOnly) break;
    }
}

float FractureSolver::remaining() const
{
    float sum=0;
    for (const auto& tip:pending) sum+=tip.energy;
    return sum;
}

// Only open edges block a ray. Ignore the incident edges at the start vertex.
FractureSolver::Segment FractureSolver::trace(const PhysObject& body,Point start,Point end) const
{
    const Point ray=end-start;
    double best=1;
    Segment result{end,false};
    for (std::size_t i=0;i<body.size();++i)
    {
        const auto& v=body.triangle(i).vertices();
        for (std::size_t e=0;e<3;++e)
        {
            if (body.neighbors(i)[e]) continue;
            const auto a=v[e].position, b=v[(e+1)%3].position;
            const double det=cross(ray,b-a);
            if (det==0) continue;
            const double t=cross(a-start,b-a)/det, u=cross(a-start,ray)/det;
            if (t*norm(ray)<=0.00025 || t>best || u< -1e-7 || u>1.0000001) continue;
            best=t;
            result={a+(b-a)*float(std::clamp(u,0.,1.)),true};
        }
    }
    return result;
}

FractureSolver::Segment FractureSolver::nextSegment(const PhysObject& body) const
{
    const auto& tip=pending.front();
    const Point delta=Point(std::cos(tip.angle),std::sin(tip.angle))*tip.length;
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
    const float affordable = energy / costPerPixel();
    const float stride = (17.f + 9.f * mat.hardness) * (1.2f - 0.45f * mat.strength);
    const float length = mat.alpha == 0 ? affordable :
        std::min(affordable, stride * std::uniform_real_distribution<float>(0.72f, 1.28f)(rng));
    pending.push_back({start, angle, axis, energy, length, age});
}

void FractureSolver::branch(Point end,const Tip& tip)
{
    // Procedural energy units. Retention is measured over 64 world pixels.
    const float distance = norm(end - tip.start);
    float pool = (tip.energy - distance * costPerPixel()) * std::pow(mat.retention, distance / 64.f);
    const float minimum = std::max(threshold(), 6.f * costPerPixel());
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
            const bool stopped=segment.stop;
            segment=trace(body,tip.start,snap);
            segment.stop|=stopped;
            result=body.split(tip.start,segment.end);
        }
    }
    if (result.status!=Status::Cut) return result;
    ++cuts;
    if (cuts>=512 || (!managed && !result.detached.empty())) pending.clear();
    else if (!segment.stop && result.detached.empty())
    {
        const auto first=pending.size();
        branch(segment.end,tip);
        if (managed)
            for (auto i=first;i<pending.size();++i) pending[i].owner=&body;
    }
    return result;
}
