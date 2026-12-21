#pragma once
#include <algorithm>
#include <numeric>
#include <vector>
#include <SFML/System/Vector2.hpp>

namespace Physics
{
    using Vec = sf::Vector2<double>;
    struct Edge { Vec a,b; };

    // Indices stay in local space. Refit the same hierarchy on transformed
    // endpoints so a ray on a shared vertex uses the exact world coordinates.
    class ColliderBVH
    {
        struct Node
        {
            Vec lo,hi;
            std::size_t first,last,left=0,right=0;
        };
        std::vector<Node> nodes;
        std::vector<std::size_t> order;
        std::size_t build(const std::vector<Edge>& edges,std::size_t first,std::size_t last,int depth)
        {
            const auto i=nodes.size();
            nodes.push_back({{},{},first,last});
            if (last-first>6)
            {
                auto mid=(first+last)/2;
                auto key=[&](std::size_t j){
                    const Vec v=edges[j].a+edges[j].b;
                    return depth%2?v.y:v.x;
                };
                std::nth_element(order.begin()+first,order.begin()+mid,order.begin()+last,
                    [&](auto a,auto b){return key(a)<key(b);});
                const auto left=build(edges,first,mid,depth+1);
                const auto right=build(edges,mid,last,depth+1);
                nodes[i].left=left;
                nodes[i].right=right;
            }
            return i;
        }
    public:
        void refit(const std::vector<Edge>& edges,const std::vector<Edge>& local)
        {
            if (edges.size()<12) { nodes.clear(); order.clear(); return; }
            if (order.size()!=edges.size())
            {
                nodes.clear();
                order.resize(edges.size());
                std::iota(order.begin(),order.end(),std::size_t{});
                build(local,0,edges.size(),0);
            }
            for (auto it=nodes.rbegin();it!=nodes.rend();++it)
            {
                auto& n=*it;
                n.lo=n.hi=edges[order[n.first]].a;
                auto include=[&](Vec p){
                    n.lo.x=std::min(n.lo.x,p.x); n.lo.y=std::min(n.lo.y,p.y);
                    n.hi.x=std::max(n.hi.x,p.x); n.hi.y=std::max(n.hi.y,p.y);
                };
                if (n.left)
                    for (auto i:{n.left,n.right}) { include(nodes[i].lo); include(nodes[i].hi); }
                else for (auto j=n.first;j<n.last;++j)
                {
                    include(edges[order[j]].a);
                    include(edges[order[j]].b);
                }
            }
        }

        template<class Accept,class Visit>
        void query(const std::vector<Edge>& edges,Accept accept,Visit visit) const
        {
            if (nodes.empty()) { for (const auto& e:edges) visit(e); return; }
            auto walk=[&](auto&& self,std::size_t i)->void {
                const auto& n=nodes[i];
                if (!accept(n.lo,n.hi)) return;
                if (n.left) { self(self,n.left); self(self,n.right); }
                else for (auto j=n.first;j<n.last;++j) visit(edges[order[j]]);
            };
            walk(walk,0);
        }
    };
}
