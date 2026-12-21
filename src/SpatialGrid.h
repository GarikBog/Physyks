#pragma once
#include "Physics.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <cstdint>

namespace Physics
{
    struct AABB { Vec lo,hi; };

    inline AABB sweptBounds(const Body& b,double dt)
    {
        const double c=std::abs(std::cos(b.angle)), s=std::abs(std::sin(b.angle));
        Vec extent=b.radius?Vec{b.radius,b.radius}:Vec{c*b.half.x+s*b.half.y,s*b.half.x+c*b.half.y};
        const double padding=std::abs(b.omega*dt)*std::hypot(b.half.x,b.half.y);
        extent+=Vec{padding,padding};
        const auto end=b.position+b.velocity*dt;
        return {Vec{std::min(b.position.x,end.x),std::min(b.position.y,end.y)}-extent,
                Vec{std::max(b.position.x,end.x),std::max(b.position.y,end.y)}+extent};
    }

    class SpatialGrid
    {
        using Pair=std::pair<std::size_t,std::size_t>;
        std::unordered_map<std::uint64_t,std::vector<std::size_t>> cells;
        std::vector<Pair> pairs;
    public:
        const auto& build(const std::vector<Body*>& bodies,double dt,double width)
        {
            cells.clear();
            pairs.clear();
            bool fallback=width<=0;
            for (std::size_t i=0;i<bodies.size() && !fallback;++i)
            {
                auto box=sweptBounds(*bodies[i],dt);
                box.lo/=width; box.hi/=width;
                if (!(box.lo.x>-1e8 && box.lo.y>-1e8 && box.hi.x<1e8 && box.hi.y<1e8)
                    || (box.hi.x-box.lo.x+2)*(box.hi.y-box.lo.y+2)>4096)
                { fallback=true; break; }
                for (int x=int(std::floor(box.lo.x));x<=box.hi.x;++x)
                    for (int y=int(std::floor(box.lo.y));y<=box.hi.y;++y)
                    {
                        const auto key=(std::uint64_t(std::uint32_t(x))<<32)|std::uint32_t(y);
                        auto& cell=cells[key];
                        for (auto j:cell)
                            if (!bodies[i]->fixed || !bodies[j]->fixed) pairs.emplace_back(i,j);
                        cell.push_back(i);
                    }
            }
            if (fallback)
            {
                pairs.clear();
                for (std::size_t i=0;i<bodies.size();++i)
                    for (std::size_t j=0;j<i;++j) pairs.emplace_back(i,j);
                return pairs;
            }
            std::sort(pairs.begin(),pairs.end());
            pairs.erase(std::unique(pairs.begin(),pairs.end()),pairs.end());
            return pairs;
        }
    };
}
