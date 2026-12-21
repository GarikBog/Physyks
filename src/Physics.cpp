#include "Physics.h"
#include "SpatialGrid.h"
#include "Game.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ostream>
#include <stdexcept>

namespace Physics
{
    namespace
    {
        constexpr double pi = std::numbers::pi;
        double dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y; }
        double cross(Vec a, Vec b) { return a.x*b.y - a.y*b.x; }
        Vec perp(Vec a) { return {-a.y, a.x}; }
        double length(Vec a) { return std::hypot(a.x, a.y); }
        Vec axis(const Body& a) { return {std::cos(a.angle), std::sin(a.angle)}; }

        struct Contact
        {
            Body& a;
            Body& b;
            Vec n, point;
            double depth;
            bool restingBox=false;
            double normalImpulse=0, tangentImpulse=0;
        };

        double extent(const Body& b, Vec n)
        {
            if (b.radius) return b.radius;
            Vec x = axis(b);
            return b.half.x*std::abs(dot(n,x)) + b.half.y*std::abs(dot(n,perp(x)));
        }

        Vec support(const Body& b, Vec n)
        {
            if (b.radius) return b.position + n*b.radius;
            Vec x = axis(b), y = perp(x);
            auto sign = [](double d) { return std::abs(d) < 1e-8 ? 0. : std::copysign(1.,d); };
            return b.position + x*(b.half.x*sign(dot(x,n))) + y*(b.half.y*sign(dot(y,n)));
        }

        using Boundary = std::vector<Edge>;

        const Boundary& boundary(const Body& b)
        {
            auto& edges = b.worldEdges;
            if (!edges.empty() && b.cachedPosition==b.position && b.cachedAngle==b.angle)
                return edges;
            b.cachedPosition=b.position;
            b.cachedAngle=b.angle;
            edges.clear();
            const Vec x = axis(b), y = perp(x);
            const auto world = [&](Vec p){ return b.position+x*p.x+y*p.y; };
            if (b.contour.empty())
            {
                const Vec u=x*b.half.x, v=y*b.half.y, p=b.position;
                edges={{p-u-v,p+u-v},{p+u-v,p+u+v},{p+u+v,p-u+v},{p-u+v,p-u-v}};
            }

            edges.reserve(b.contour.size());
            for (const auto& e : b.contour) edges.push_back({world(e.a),world(e.b)});
            b.index.refit(edges,b.contour);
            return edges;
        }

        struct Nearest
        {
            Vec point{};
            double distance = INFINITY;
            bool inside = false;
        };

        // Even-odd parity works for concavities and holes, independent of winding.
        Nearest nearest(Vec p, const Body& target,bool insideOnly=false)
        {
            Nearest r;
            const auto& edges=target.worldEdges;
            target.index.query(edges,[&](Vec lo,Vec hi){
                return hi.x>=p.x && lo.y<=p.y && hi.y>p.y;
            },[&](Edge e){
                const auto [a,b]=e;
                const Vec d=b-a;
                if ((a.y>p.y)!=(b.y>p.y) && p.x<a.x+d.x*(p.y-a.y)/d.y)
                    r.inside=!r.inside;
            });
            if (insideOnly && !r.inside) return r;
            double best=INFINITY;
            target.index.query(edges,[&](Vec lo,Vec hi){
                const Vec delta{std::clamp(p.x,lo.x,hi.x)-p.x,std::clamp(p.y,lo.y,hi.y)-p.y};
                return dot(delta,delta)<=best;
            },[&](Edge e){
                const Vec d=e.b-e.a;
                const Vec q=e.a+d*std::clamp(dot(p-e.a,d)/dot(d,d),0.,1.);
                const double dist=dot(q-p,q-p);
                if (dist<best) { best=dist; r.point=q; }
            });
            r.distance=std::sqrt(best);
            return r;
        }

        void meshContact(Body& a, Body& b, std::vector<Contact>& hits)
        {
            const Vec delta=b.position-a.position;
            for (Vec n : {Vec{1,0},Vec{0,1}})
                if (std::abs(dot(delta,n))>extent(a,n)+extent(b,n)) return;
            const auto& right=boundary(b);
            if (a.radius)
            {
                const auto r=nearest(a.position,b);
                if (!r.inside && r.distance>a.radius) return;
                Vec n=r.distance>1e-10 ? (r.point-a.position)/r.distance : Vec{1,0};
                if (r.inside) n=-n;
                hits.push_back({a,b,n,r.point,a.radius+(r.inside?r.distance:-r.distance)});
                return;
            }
            const auto& left=boundary(a);
            // Sample vertices and interior spans between crossings. The latter
            // catch intersecting thin arms even when no vertex is inside.
            Contact best{a,b,{},{},1e-8};
            struct Candidate { Vec point,normal; double depth; };
            std::vector<Candidate> candidates;
            auto probe=[&](const Boundary& from,const Body& into,double sign)
            {
                // Reject whole edges outside the other body's world bounds
                // before parity, nearest-point and edge intersection queries.
                const auto bounds=sweptBounds(into,0);
                auto test=[&](Vec p)
                {
                    if (p.x<bounds.lo.x || p.x>bounds.hi.x || p.y<bounds.lo.y || p.y>bounds.hi.y) return;
                    const auto r=nearest(p,into,true);
                    if (!r.inside || r.distance<=1e-8) return;
                    candidates.push_back({(p+r.point)*.5,(p-r.point)*(sign/r.distance),r.distance});
                    if (r.distance<=best.depth) return;
                    best.depth=r.distance;
                    best.n=(p-r.point)*(sign/r.distance);
                    best.point=(p+r.point)*.5;
                };
                std::vector<double> cuts;
                for (auto [u,v] : from)
                {
                    if (std::max(u.x,v.x)<bounds.lo.x || std::min(u.x,v.x)>bounds.hi.x ||
                        std::max(u.y,v.y)<bounds.lo.y || std::min(u.y,v.y)>bounds.hi.y) continue;
                    test(u);
                    test(v);
                    test((u+v)*.5);
                    cuts.clear();
                    const Vec d=v-u;
                    into.index.query(into.worldEdges,[&](Vec lo,Vec hi){
                        return hi.x>=std::min(u.x,v.x) && lo.x<=std::max(u.x,v.x)
                            && hi.y>=std::min(u.y,v.y) && lo.y<=std::max(u.y,v.y);
                    },[&](Edge e){
                        auto [p,q]=e;
                        const double det=cross(d,q-p);
                        if (std::abs(det)<1e-14) return;
                        const double t=cross(p-u,q-p)/det, k=cross(p-u,d)/det;
                        if (t>=0 && t<=1 && k>=0 && k<=1) cuts.push_back(t);
                    });
                    std::sort(cuts.begin(),cuts.end());
                    for (std::size_t i=1;i<cuts.size();++i)
                        test(u+d*((cuts[i-1]+cuts[i])*.5));
                }
            };
            probe(left,b,1);
            probe(right,a,-1);
            if (candidates.empty()) return;
            hits.push_back(best);
            // Preserve a second, separated support on a nearly parallel face.
            // Only the deepest contact receives positional correction.
            double span=.001;
            const Candidate* second=nullptr;
            for (const auto& c:candidates)
            {
                const double distance=std::abs(cross(best.n,c.point-best.point));
                if (distance>span && dot(best.n,c.normal)>.995 && c.depth>=best.depth*.8)
                {
                    span=distance;
                    second=&c;
                }
            }
            if (second) hits.push_back({a,b,second->normal,second->point,0});
        }

        // First contact with a static boundary: each segment swept by the
        // ball radius consists of two offset lines and round endpoints.
        double sweepBoundary(const Body& ball,const Body& mesh,double end,Vec& normal)
        {
            const Vec v=ball.velocity;
            const double vv=dot(v,v), r=ball.radius;
            if (!vv) return end;
            for (auto [a,b] : boundary(mesh))
            {
                const Vec d=b-a, n=perp(d)/length(d);
                const double speed=dot(v,n);
                if (std::abs(speed)>1e-12)
                {
                    const double t=(-std::copysign(r,speed)-dot(ball.position-a,n))/speed;
                    const double along=dot(ball.position+v*t-a,d);
                    if (t>=0 && t<end && along>=0 && along<=dot(d,d))
                    {
                        normal=speed>0?n:-n;
                        end=t;
                    }
                }
                for (Vec corner : {a,b})
                {
                    const Vec q=ball.position-corner;
                    const double k=dot(q,v), disc=k*k-vv*(dot(q,q)-r*r);
                    if (disc<0 || k>=0) continue;
                    const double t=(-k-std::sqrt(disc))/vv;
                    if (t>=0 && t<end) { normal=-(q+v*t)/r; end=t; }
                }
            }
            return end;
        }

        void collide(Body& a, Body& b, std::vector<Contact>& hits)
        {
            if (a.fixed && b.fixed) return;
            if (!a.radius && b.radius) return collide(b,a,hits);
            if (!a.contour.empty() || !b.contour.empty()) return meshContact(a,b,hits);
            Vec d = b.position - a.position;
            if (a.radius && b.radius)
            {
                double dist = length(d), depth = a.radius+b.radius-dist;
                if (depth < 0) return;
                Vec n = dist > 0 ? d/dist : Vec{1,0};
                hits.push_back({a,b,n,a.position+n*(a.radius-depth/2),depth});
                return;
            }
            if (a.radius)
            {
                Vec x = axis(b), y = perp(x);
                double u = dot(-d,x), v = dot(-d,y);
                Vec p = b.position + x*std::clamp(u,-b.half.x,b.half.x)
                                  + y*std::clamp(v,-b.half.y,b.half.y);
                double dist = length(p-a.position);
                if (dist > a.radius) return;
                if (dist > 1e-10)
                    hits.push_back({a,b,(p-a.position)/dist,p,a.radius-dist});
                else
                {
                    double dx = b.half.x-std::abs(u), dy = b.half.y-std::abs(v);
                    Vec n = dx < dy ? x*std::copysign(-1.,u) : y*std::copysign(-1.,v);
                    hits.push_back({a,b,n,a.position-n*std::min(dx,dy),a.radius+std::min(dx,dy)});
                }
                return;
            }

            // SAT on both local bases; choose a representative point in the shared span.
            Vec n{};
            double depth = INFINITY;
            for (Vec dir : {axis(a),perp(axis(a)),axis(b),perp(axis(b))})
            {
                double overlap = extent(a,dir)+extent(b,dir)-std::abs(dot(d,dir));
                if (overlap < 0) return;
                if (overlap < depth)
                {
                    depth = overlap;
                    n = dot(d,dir) < 0 ? -dir : dir;
                }
            }
            Vec t = perp(n);
            Vec pa = support(a,n), pb = support(b,-n);
            double lo = std::max(dot(a.position,t)-extent(a,t),dot(b.position,t)-extent(b,t));
            double hi = std::min(dot(a.position,t)+extent(a,t),dot(b.position,t)+extent(b,t));
            auto face = [n](Vec x) { return std::abs(dot(n,x)) < 1e-8 || std::abs(cross(n,x)) < 1e-8; };
            // A flat support needs two points to resist rocking. Only use
            // the far end if its gap fits within the penetration tolerance.
            const double alignment=std::min(std::abs(cross(axis(a),axis(b))),
                                            std::abs(dot(axis(a),axis(b))));
            if (hi-lo>1e-6 && alignment*(hi-lo)<=std::min(.0001,depth+1e-8))
            {
                const Vec center=n*dot((pa+pb)/2.,n);
                hits.push_back({a,b,n,center+t*lo,depth});
                hits.push_back({a,b,n,center+t*hi,0});
                return;
            }
            double along = !face(axis(a)) ? dot(pa,t) : !face(axis(b)) ? dot(pb,t) : (lo+hi)/2;
            Vec p = n*dot((pa+pb)/2.,n) + t*std::clamp(along,lo,std::max(lo,hi));
            hits.push_back({a,b,n,p,depth});
        }

        // Sweep a moving circle against the rounded rectangle (box + radius).
        // Straight sides and corner arcs are checked separately to avoid false corner hits.
        double sweep(const Body& a, const Body& b, double end, Vec& normal)
        {
            if (!b.contour.empty())
            {
                // CCD visits every static obstacle, including distant rubble.
                const auto path=sweptBounds(a,end), box=sweptBounds(b,0);
                if (path.hi.x<box.lo.x || path.lo.x>box.hi.x ||
                    path.hi.y<box.lo.y || path.lo.y>box.hi.y) return end;
                return sweepBoundary(a,b,end,normal);
            }
            Vec x = axis(b), y = perp(x), d = a.position-b.position;
            auto side = [&](Vec n, Vec t, double half, double width) {
                double speed = dot(a.velocity,n);
                if (speed >= 0) return;
                double hit = (half+a.radius-dot(d,n))/speed;
                if (hit >= 0 && hit < end && std::abs(dot(d+a.velocity*hit,t)) <= width)
                {
                    normal = -n;
                    end = hit;
                }
            };
            for (double sign : {-1.,1.})
            {
                side(x*sign,y,b.half.x,b.half.y);
                side(y*sign,x,b.half.y,b.half.x);
            }
            double vv = dot(a.velocity,a.velocity);
            if (vv == 0) return end;
            for (double i : {-1.,1.})
                for (double j : {-1.,1.})
                {
                    Vec q = d-x*(i*b.half.x)-y*(j*b.half.y);
                    double k = dot(q,a.velocity);
                    double disc = k*k-vv*(dot(q,q)-a.radius*a.radius);
                    if (disc < 0 || k >= 0) continue;
                    double hit = (-k-std::sqrt(disc))/vv;
                    Vec out = q+a.velocity*hit;
                    if (hit < 0 || hit >= end || dot(out,x)*i < 0 || dot(out,y)*j < 0) continue;
                    end = hit;
                    normal = -out/a.radius;
                }
            return end;
        }

        void solve(Contact& c, bool first, World& world)
        {
            auto& [a,b,n,p,depth,restingBox,normalImpulse,tangentImpulse] = c;
            Vec r = p-a.position, s = p-b.position;
            auto relative = [&] { return b.velocity + perp(s)*b.omega - a.velocity - perp(r)*a.omega; };
            auto effective = [&](Vec dir) {
                double x = cross(r,dir), y = cross(s,dir);
                return a.inverseMass()+b.inverseMass()+x*x*a.inverseInertia()+y*y*b.inverseInertia();
            };
            auto apply = [&](Vec j) {
                a.impulse(-j,p);
                b.impulse(j,p);
            };
            double vn = dot(relative(),n);
            constexpr double bounceThreshold = .2;
            if (first)
                restingBox=vn>=-bounceThreshold && !a.radius && !b.radius &&
                    a.contour.empty() && b.contour.empty();
            if (vn < 0 || normalImpulse>0)
            {
                double e = first && vn < -bounceThreshold ? std::min(a.restitution,b.restitution) : 0;
                double j = -(1+e)*vn/effective(n);
                // Adjust the load at each end of a support without pulling the bodies together.
                if (restingBox)
                {
                    j=std::max(-normalImpulse,j);
                    normalImpulse+=j;
                }
                // Dissipation depends on closing speed. The work done by a
                // driven surface (e.g. the bucket) can increase world kinetic energy.
                apply(n*j);
                const double loss = -.5*j*vn*(1-e);
                world.impactLoss += loss;
                if (first && vn < -bounceThreshold && loss > 0)
                    world.impacts.push_back({a.id,b.id,p,n,loss,j,a.position,b.position,a.angle,b.angle});
                Vec t = perp(n);
                double limit = std::sqrt(a.friction*b.friction)*(restingBox?normalImpulse:j);
                const double vt=dot(relative(),t), inverseMass=effective(t);
                const double jt=std::clamp(-vt/inverseMass,-limit-tangentImpulse,limit-tangentImpulse);
                if (restingBox) tangentImpulse+=jt;
                apply(t*jt);
                world.frictionLoss -= jt*(vt+.5*jt*inverseMass);
            }
            if (first)
            {
                constexpr double slop = .0001;
                // Two columns under one beam must not each correct the full penetration.
                const double correction=restingBox ? .35 : .8;
                Vec adjust = n*(correction*std::max(0.,depth-slop)/(a.inverseMass()+b.inverseMass()));
                a.position -= adjust*a.inverseMass();
                b.position += adjust*b.inverseMass();
            }
        }
    }

    sf::Vector2f screen(Vec p)
    {
        return {float(scale*p.x),float(Game::window_height-scale*p.y)};
    }

    Body Body::sphere(Vec center, double r, double density)
    {
        if (!(r > 0 && density > 0)) throw std::invalid_argument("Invalid sphere");
        Body b;
        b.position = center;
        b.radius = r;
        b.mass = density*4*pi*r*r*r/3;
        b.inertia = .4*b.mass*r*r;
        return b;
    }

    Body Body::box(Vec center, Vec size, double m)
    {
        if (!(size.x > 0 && size.y > 0 && m > 0)) throw std::invalid_argument("Invalid box");
        Body b;
        b.position = center;
        b.half = size/2.;
        b.mass = m;
        b.inertia = m*dot(size,size)/12;
        return b;
    }

    void Body::addForce(Vec f, Vec point)
    {
        if (f!=Vec{}) wake();
        force += f;
        torque += cross(point-position,f);
    }

    void Body::impulse(Vec j, Vec point)
    {
        if (sleeping && j!=Vec{}) wake();
        velocity += j*inverseMass();
        omega += cross(point-position,j)*inverseInertia();
    }

    double Body::kinetic() const
    {
        return .5*(mass*dot(velocity,velocity)+inertia*omega*omega);
    }

    void World::advance(const std::vector<Body*>& bodies, double elapsed)
    {
        if (step <= 0 || maxSubstep <= 0 || !std::isfinite(elapsed) || elapsed < 0)
            throw std::invalid_argument("Invalid time step");
        stats = {};
        stats.bodies = bodies.size();
        for (auto* b : bodies)
        {
            b->worldEdges.clear(); // Public geometry may change between calls.
            stats.edges += b->contour.size();
        }
        SpatialGrid grid;
        std::vector<Contact> hits;
        std::vector<Contact*> supports;
        const double width=bodies.size()<gridThreshold?0:cellSize;
        impacts.clear();
        Body floor = Body::box({0,ground},{1,1},1);
        floor.fixed = true;
        floor.restitution = 1;
        accumulator += elapsed;
        while (accumulator + 1e-12 >= step)
        {
            accumulator -= step;
            for (auto* b:bodies)
            {
                b->previousPosition=b->position;
                b->previousAngle=b->angle;
                b->hasPrevious=true;
            }
            double remaining = step;
            contacts.clear();
            while (remaining > 1e-12)
            {
                const auto firstImpact=impacts.size();
                ++stats.substeps;
                double h = std::min(maxSubstep,remaining);
                // Bound travel only for nearby moving pairs. Static obstacles
                // already have continuous circle collision detection.
                for (auto* b : bodies)
                {
                    b->force = {};
                    b->torque = 0;
                }
                auto size=[](const Body& b){return b.radius?b.radius:std::min(b.half.x,b.half.y);};
                auto reach=[](const Body& b){return b.radius?b.radius:length(b.half);};
                for (auto [i,j]:grid.build(bodies,h,width))
                    {
                        const auto& a=*bodies[i];
                        const auto& b=*bodies[j];
                        if ((a.fixed && b.fixed) || (a.radius && b.fixed && !b.radius)
                            || (b.radius && a.fixed && !a.radius)) continue;
                        const double speed=length(a.velocity-b.velocity)
                            +std::abs(a.omega)*reach(a)+std::abs(b.omega)*reach(b);
                        if (speed<=0 || length(a.position-b.position)>reach(a)+reach(b)+speed*h) continue;
                        h=std::min(h,std::max(std::min(step,maxSubstep)/16,
                            .25*std::min(size(a),size(b))/speed));
                    }
                if (forces) forces(h);
                for (auto* b : bodies)
                {
                    if (b->sleeping && (b->velocity!=Vec{} || b->omega!=0 || b->force!=Vec{} || b->torque!=0))
                        b->wake();
                    if (b->fixed || b->sleeping) continue;
                    Vec u = b->velocity-wind;
                    Vec dragForce = u*(-.5*airDensity*drag*pi*b->radius*b->radius*length(u));
                    airLoss -= dot(dragForce,b->velocity)*h;
                    b->velocity += ((b->force+dragForce)/b->mass + Vec{0,-gravity})*h;
                    b->omega += b->torque*h/b->inertia;
                }
                // Split free flight at the earliest static impact.
                for (auto* b : bodies)
                {
                    if (b->fixed || b->sleeping) continue;
                    double flight = h;
                    Body* obstacle = nullptr;
                    Vec normal{0,-1};
                    if (b->radius)
                    {
                        double gap = b->position.y-ground-b->radius;
                        if (gap > 0 && gap+b->velocity.y*h <= 0)
                        {
                            flight = -gap/b->velocity.y;
                            obstacle = &floor;
                        }
                        for (auto* other : bodies)
                        {
                            if (!other->fixed || other->radius) continue;
                            double hit = sweep(*b,*other,flight,normal);
                            if (hit < flight)
                            {
                                obstacle = other;
                                flight = hit;
                            }
                        }
                    }
                    if (obstacle)
                    {
                        b->position += b->velocity*flight;
                        Vec point = b->position+normal*b->radius;
                        Contact c{*b,*obstacle,normal,point,0};
                        solve(c,true,*this);
                        ++stats.contacts;
                        contacts.push_back(point);
                        b->position += b->velocity*(h-flight);
                    }
                    else b->position += b->velocity*h;
                    b->angle += b->omega*h;
                }
                hits.clear();
                const auto& pairs=grid.build(bodies,0,width);
                std::size_t pairIndex=0;
                for (std::size_t i = 0; i < bodies.size(); ++i)
                {
                    auto& b = *bodies[i];
                    if (!b.fixed && !b.contour.empty())
                    {
                        // Keep both ends of a resting face, independent of triangulation.
                        const auto& edges=boundary(b);
                        Vec low{0,INFINITY};
                        for (auto [u,v] : edges)
                            for (Vec q : {u,v}) if (q.y<low.y) low=q;
                        if (low.y<=ground)
                        {
                            Vec left=low, right=low;
                            for (auto [u,v] : edges)
                                for (Vec q : {u,v})
                                {
                                    if (q.y>ground || q.y>low.y+1e-4) continue;
                                    if (q.x<left.x) left=q;
                                    if (q.x>right.x) right=q;
                                }
                            // Correct penetration only once for this body.
                            hits.push_back({b,floor,{0,-1},left,ground-low.y});
                            if (right.x-left.x>1e-7)
                                hits.push_back({b,floor,{0,-1},right,0});
                        }
                    }
                    else if (!b.fixed)
                    {
                        const Vec p=support(b,{0,-1});
                        if (p.y<=ground) hits.push_back({b,floor,{0,-1},p,ground-p.y});
                    }
                    while (pairIndex<pairs.size() && pairs[pairIndex].first==i)
                        collide(b,*bodies[pairs[pairIndex++].second],hits);
                }
                stats.pairs += pairs.size();
                stats.contacts += hits.size();
                for (auto& c : hits) contacts.push_back(c.point);
                // Recheck support each step. Moving contacts wake resting bodies.
                for (auto& hit:hits)
                {
                    auto wakeOnMotion=[](Body& resting,const Body& other){
                        if (resting.sleeping && !other.fixed && !other.sleeping &&
                            (length(other.velocity)>.08 || std::abs(other.omega)>.08)) resting.wake();
                    };
                    wakeOnMotion(hit.a,hit.b);
                    wakeOnMotion(hit.b,hit.a);
                }
                constexpr int iterations = 10;
                for (int i = 0; i < iterations; ++i)
                    for (auto& c : hits)
                        if (!(c.a.sleeping || c.a.fixed) || !(c.b.sleeping || c.b.fixed))
                            solve(c,i == 0,*this);
                // Only quiet box stacks need more iterations to distribute support loads.
                for (auto& c:hits)
                    if (c.restingBox) supports.push_back(&c);
                if (!supports.empty())
                    for (int i=0;i<iterations;++i)
                        for (auto* c:supports) solve(*c,false,*this);
                supports.clear();
                for (auto* b:bodies)
                {
                    if (b->fixed) continue;
                    const bool supported=std::any_of(hits.begin(),hits.end(),[&](const Contact& c){
                        return (&c.a==b && c.n.y<-.5) || (&c.b==b && c.n.y>.5);
                    });
                    if (!supported || length(b->velocity)>.015 || std::abs(b->omega)>.02)
                        b->wake();
                    else if ((b->quietTime+=h)>.5)
                    {
                        b->sleeping=true;
                        b->velocity={};
                        b->omega=0;
                    }
                }
                // Damage starts on contact entry. Keep solving impulses on persistent contacts.
                std::set<std::pair<unsigned,unsigned>> touching;
                for (const auto& contact:hits)
                    touching.insert(std::minmax(contact.a.id,contact.b.id));
                auto write=firstImpact;
                for (auto k=firstImpact;k<impacts.size();++k)
                {
                    const auto& hit=impacts[k];
                    const std::pair<unsigned,unsigned> key=std::minmax(hit.a,hit.b);
                    if (key.second && previousContacts.contains(key)) continue;
                    impacts[write++]=hit;
                }
                impacts.resize(write);
                previousContacts.swap(touching);
                time += h;
                remaining -= h;
                if (afterContacts) afterContacts(h);
            }
        }
        for (auto* b:bodies) if (b->sleeping) ++stats.sleeping;
    }

    void World::draw(sf::RenderWindow& window, const std::vector<Body*>& bodies) const
    {
        std::vector<sf::Vertex> lines;
        lines.reserve(2*(stats.edges+bodies.size()));
        for (auto* b : bodies)
        {
            if (!b->contour.empty())
                for (auto [u,v] : boundary(*b))
                {
                    lines.emplace_back(screen(u),sf::Color::Green);
                    lines.emplace_back(screen(v),sf::Color::Green);
                }
            lines.emplace_back(screen(b->position),sf::Color::Cyan);
            lines.emplace_back(screen(b->position+b->velocity*.1),sf::Color::Cyan);
        }
        if (!lines.empty()) window.draw(lines.data(),lines.size(),sf::Lines);
        sf::CircleShape marker(3);
        marker.setOrigin(3,3);
        marker.setFillColor(sf::Color::Red);
        for (Vec p : contacts)
        {
            marker.setPosition(screen(p));
            window.draw(marker);
        }
    }

    void World::exportState(std::ostream& out, const std::vector<Body*>& bodies) const
    {
        out << "time,id,x,y,vx,vy,angle,omega,mass,inertia,kinetic,potential,airLoss,impactLoss,frictionLoss\n";
        for (auto* b : bodies)
            out << time << ',' << b->id << ',' << b->position.x << ',' << b->position.y << ','
                << b->velocity.x << ',' << b->velocity.y << ',' << b->angle << ',' << b->omega << ','
                << b->mass << ',' << b->inertia << ',' << b->kinetic() << ','
                << b->mass*gravity*(b->position.y-ground) << ',' << airLoss << ','
                << impactLoss << ',' << frictionLoss << '\n';
    }
}
