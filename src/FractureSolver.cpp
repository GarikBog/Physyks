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
    if (!body.hitTest(start))
    {
        const auto spans=body.clippedStroke(start,start+impact.direction);
        if (spans.empty()) return;
        start=spans.front().from; // travel in air is free
    }
    pending.push_back({start,std::atan2(impact.direction.y,impact.direction.x),impact.energy});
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
    const auto& tip=pending.back();
    const float length=tip.energy*(1-mat.retention)/(0.12f+0.4f*mat.strength);
    const Point delta=Point(std::cos(tip.angle),std::sin(tip.angle))*length;
    return trace(body,tip.start,tip.start+delta);
}

std::optional<PhysObject::Stroke> FractureSolver::preview(const PhysObject& body) const
{
    if (!active()) return {};
    return PhysObject::Stroke{pending.back().start,nextSegment(body).end};
}

void FractureSolver::branch(Point end,const Tip& tip)
{
    const float pool=tip.energy*mat.retention-mat.branchLoss;
    if (pool<threshold()) return;
    const int limit=1+int(std::round(3*(1-mat.hardness)));
    int count=std::uniform_int_distribution<int>(std::max(1,limit-1),limit)(rng);
    if (mat.alpha==0) count=1;
    while (count>1 && count*threshold()>pool) --count;
    std::uniform_real_distribution<float> random(0.f,1.f);
    std::vector<float> weights(count);
    float sum=0;
    for (auto& w:weights) { w=0.3f+random(rng); sum+=w; }
    const float spread=mat.alpha*std::numbers::pi_v<float>/180.f;
    for (int i=0;i<count;++i)
    {
        const float angle=tip.angle+spread*(2*(i+0.1f+0.8f*random(rng))/count-1);
        const float energy=threshold()+(pool-count*threshold())*weights[i]/sum;
        pending.push_back({end,angle,energy});
    }
}

PhysObject::SplitResult FractureSolver::step(PhysObject& body)
{
    using Status=PhysObject::SplitResult::Status;
    if (!active()) return {};
    const Tip tip=pending.back();
    auto segment=nextSegment(body);
    pending.pop_back();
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
    if (!result.detached.empty() || cuts>=512) pending.clear();
    else if (!segment.stop) branch(segment.end,tip);
    return result;
}
