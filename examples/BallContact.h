#pragma once

#include "FractureSolver.h"
#include <algorithm>
#include <cmath>

// A swept disk and a small flattened contact patch in world coordinates.
struct BallContact
{
    using Point = PhysObject::Point;
    using Sample = FractureSolver::Sample;
    static constexpr float radius = 18.f;
    static constexpr float compression = 3.f;
    Point center{};
    float travel = 0;
    std::vector<Sample> samples;

    static float dot(Point a, Point b) { return a.x*b.x + a.y*b.y; }
    static Point perp(Point p) { return {-p.y,p.x}; }

    static std::optional<BallContact> sweep(const PhysObject& body, Point from, Point to)
    {
        const Point delta=to-from;
        const float length=std::hypot(delta.x,delta.y);
        if (length<0.01f) return {};
        const Point direction=delta/length;
        BallContact hit;
        // A gesture starting inside the material acts as a local circular stamp.
        const auto initialFace=body.hitTest(from);
        bool interior=initialFace.has_value();
        if (initialFace)
            for (std::size_t e=0;e<3;++e)
                if (!body.neighbors(*initialFace)[e] &&
                    body.triangle(*initialFace).onEdge(e,from,0.00025)) interior=false;
        if (interior)
        {
            hit.center=body.hitTest(to) ? to : from;
            const auto radial=body.material().hardness*(1.f-body.material().strength);
            const int count=radial>0.45f ? 6 : 3;
            for (int i=0;i<count;++i)
            {
                const float offset=6.2831853f*i/count;
                const Point ray=direction*std::cos(offset)+perp(direction)*std::sin(offset);
                const Point p=hit.center+ray*radius;
                if (body.hitTest(p)) hit.samples.push_back({p,ray,offset==0 ? 2.f : 1.f});
            }
            if (!hit.samples.empty()) return hit;
            return {};
        }

        // Find first contact against outer edges and their rounded end caps.
        // Shared edges and internal cracks are not obstacles for the ball.
        auto edges=[&](auto visit)
        {
            for (std::size_t i=0; i<body.size(); ++i)
            {
                const auto& t=body.triangle(i);
                const auto& v=t.vertices();
                for (std::size_t e=0; e<3; ++e)
                {
                    if (body.neighbors(i)[e] || t.cracked(e)) continue;
                    const auto a=v[e].position, b=v[(e+1)%3].position;
                    Point normal=perp(b-a)/std::hypot(b.x-a.x,b.y-a.y);
                    if (dot(normal,v[(e+2)%3].position-a)<0) normal=-normal;
                    visit(a,b,normal);
                }
            }
        };
        Point contact{}, inward{};
        hit.travel=length+1;
        edges([&](Point a,Point b,Point n)
        {
            const float speed=dot(direction,n);
            if (speed<=0.0001f) return;
            const float distance=dot(a-from,n);
            const float t=std::max(0.f,(distance-radius)/speed);
            const Point p=from+direction*t+n*std::min(distance,radius);
            if (distance>=0 && t<=length && t<hit.travel && dot(p-a,p-b)<=0)
            {
                hit.travel=t;
                contact=p;
                inward=n;
            }
            for (Point end : {a,b})
            {
                const Point v=end-from;
                const float along=dot(v,direction);
                const float side=dot(v,perp(direction));
                if (along<0 || std::abs(side)>=radius) continue;
                const float entry=std::max(0.f,along-std::sqrt(radius*radius-side*side));
                if (entry>length || entry>=hit.travel) continue;
                const auto diff=v-direction*entry;
                const Point axis=diff/std::max(0.001f,std::hypot(diff.x,diff.y));
                if (dot(axis,n)<=0) continue;
                hit.travel=entry;
                contact=end;
                inward=axis;
            }
        });
        if (hit.travel>length) return {};
        hit.travel=std::max(0.f,hit.travel);
        hit.center=contact-inward*(radius-compression);
        const Point tangent=perp(inward);
        const float half=std::sqrt(compression*(2*radius-compression));
        const Point aim=direction*0.65f+inward*0.35f;
        hit.samples.push_back({contact,aim,2.f});
        // Project the sides of the patch onto real edges, even after subdivision.
        for (float side : {-1.f,1.f})
        {
            const Point p=contact+tangent*(side*half);
            bool onWall=false;
            edges([&](Point a,Point b,Point n)
            {
                if (dot(inward,n)>0.999f && std::abs(dot(p-a,n))<0.001f && dot(p-a,p-b)<=0)
                    onWall=true;
            });
            if (onWall) hit.samples.push_back({p,aim+tangent*(side*0.48f),1.f});
        }
        return hit;
    }
};
