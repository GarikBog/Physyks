#include "Physics.h"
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

        void collide(Body& a, Body& b, std::vector<Contact>& hits)
        {
            if (a.fixed && b.fixed) return;
            if (!a.radius && b.radius) return collide(b,a,hits);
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
            double along = !face(axis(a)) ? dot(pa,t) : !face(axis(b)) ? dot(pb,t) : (lo+hi)/2;
            Vec p = n*dot((pa+pb)/2.,n) + t*std::clamp(along,lo,std::max(lo,hi));
            hits.push_back({a,b,n,p,depth});
        }

        // Sweep a moving circle against the rounded rectangle (box + radius).
        // Straight sides and corner arcs are checked separately to avoid false corner hits.
        double sweep(const Body& a, const Body& b, double end, Vec& normal)
        {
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
            auto& [a,b,n,p,depth] = c;
            Vec r = p-a.position, s = p-b.position;
            auto relative = [&] { return b.velocity + perp(s)*b.omega - a.velocity - perp(r)*a.omega; };
            auto effective = [&](Vec dir) {
                double x = cross(r,dir), y = cross(s,dir);
                return a.inverseMass()+b.inverseMass()+x*x*a.inverseInertia()+y*y*b.inverseInertia();
            };
            auto apply = [&](Vec j) {
                double before = a.kinetic()+b.kinetic();
                a.impulse(-j,p);
                b.impulse(j,p);
                return before-a.kinetic()-b.kinetic();
            };
            double vn = dot(relative(),n);
            if (vn < 0)
            {
                constexpr double bounceThreshold = .2;
                double e = first && vn < -bounceThreshold ? std::min(a.restitution,b.restitution) : 0;
                double j = -(1+e)*vn/effective(n);
                const double loss = apply(n*j);
                world.impactLoss += loss;
                if (first && vn < -bounceThreshold && loss > 0)
                    world.impacts.push_back({a.id,b.id,p,n,loss});
                Vec t = perp(n);
                double limit = std::sqrt(a.friction*b.friction)*j;
                world.frictionLoss += apply(t*std::clamp(-dot(relative(),t)/effective(t),-limit,limit));
            }
            if (first)
            {
                constexpr double slop = .0001, correction = .8;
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
        force += f;
        torque += cross(point-position,f);
    }

    void Body::impulse(Vec j, Vec point)
    {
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
        impacts.clear();
        Body floor = Body::box({0,ground},{1,1},1);
        floor.fixed = true;
        floor.restitution = 1;
        accumulator += elapsed;
        while (accumulator + 1e-12 >= step)
        {
            accumulator -= step;
            double remaining = step;
            contacts.clear();
            while (remaining > 1e-12)
            {
                double h = std::min(maxSubstep,remaining);
                double smallest = INFINITY, speed = 0;
                for (auto* b : bodies)
                {
                    b->force = {};
                    b->torque = 0;
                    smallest = std::min(smallest,b->radius ? b->radius : std::min(b->half.x,b->half.y));
                    speed = std::max(speed,length(b->velocity)+std::abs(b->omega)*length(b->half));
                }
                // Limit relative travel even for moving or rotating thin obstacles.
                if (speed > 0) h = std::min(h,.25*smallest/speed);
                if (forces) forces(h);
                for (auto* b : bodies)
                {
                    if (b->fixed) continue;
                    Vec u = b->velocity-wind;
                    Vec dragForce = u*(-.5*airDensity*drag*pi*b->radius*b->radius*length(u));
                    airLoss -= dot(dragForce,b->velocity)*h;
                    b->velocity += ((b->force+dragForce)/b->mass + Vec{0,-gravity})*h;
                    b->omega += b->torque*h/b->inertia;
                }
                // Split free flight at the earliest static impact.
                for (auto* b : bodies)
                {
                    if (b->fixed) continue;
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
                        contacts.push_back(point);
                        b->position += b->velocity*(h-flight);
                    }
                    else b->position += b->velocity*h;
                    b->angle += b->omega*h;
                }
                std::vector<Contact> hits;
                for (std::size_t i = 0; i < bodies.size(); ++i)
                {
                    auto& b = *bodies[i];
                    Vec p = support(b,{0,-1});
                    if (!b.fixed && p.y <= ground)
                        hits.push_back({b,floor,{0,-1},p,ground-p.y});
                    for (std::size_t j = 0; j < i; ++j) collide(b,*bodies[j],hits);
                }
                for (auto& c : hits) contacts.push_back(c.point);
                constexpr int iterations = 10;
                for (int i = 0; i < iterations; ++i)
                    for (auto& c : hits) solve(c,i == 0,*this);
                time += h;
                remaining -= h;
                if (afterContacts) afterContacts(h);
            }
        }
    }

    void World::draw(sf::RenderWindow& window, const std::vector<Body*>& bodies) const
    {
        for (auto* b : bodies)
        {
            sf::Vertex line[] = {{screen(b->position),sf::Color::Blue},
                                 {screen(b->position+b->velocity*.1),sf::Color::Blue}};
            window.draw(line,2,sf::Lines);
        }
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
