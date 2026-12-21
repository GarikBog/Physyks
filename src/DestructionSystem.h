#pragma once

#include "FractureSolver.h"
#include <numbers>
#include "ITickableObject.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "Game.h"

// Game invokes ProcessImpacts once per frame. Instances control manual demo playback.
class DestructionSystem : public ITickableObject
{
    using Point = PhysObject::Point;
    using Status = PhysObject::SplitResult::Status;
    FractureSolver playback;
    float elapsed=0;

    bool hasTarget() const
    {
        const auto& objects = Game::GetPhysObjects();
        auto* target = playback.pending.front().owner;
        return std::find(objects.begin(),objects.end(),target)!=objects.end()
            && target->destructible.has_value();
    }

    static bool touchesBase(const PhysObject& body,float y)
    {
        // A single vertex on the foundation is not a fixed edge.
        for (std::size_t i=0; i<body.size(); ++i)
        {
            const auto& t=body.triangle(i);
            const auto& v=t.vertices();
            for (std::size_t e=0;e<3;++e)
                if (!body.neighbors(i)[e] && !t.cracked(e) &&
                    std::abs(v[e].position.y-y)<0.001f &&
                    std::abs(v[(e+1)%3].position.y-y)<0.001f)
                    return true;
        }
        return false;
    }

    static double area(const PhysObject& mesh)
    {
        double sum = 0;
        for (std::size_t i=0; i<mesh.size(); ++i) sum += mesh.triangle(i).area();
        return sum;
    }

    static void rebuild(PhysObject& mesh, const Physics::Body& parent, double density)
    {
        const auto center = mesh.centroid();
        if (center != mesh.pivot()) mesh.setPivot(center);
        const double angle = -mesh.rotation()*std::numbers::pi/180.;
        const double c = std::cos(angle), s = std::sin(angle);
        Physics::Body fragment;
        fragment.position = {center.x/Physics::scale,(Game::window_height-center.y)/Physics::scale};
        for (std::size_t i=0; i<mesh.size(); ++i)
        {
            const auto& t = mesh.triangle(i);
            Physics::Vec local[3];
            for (std::size_t e=0; e<3; ++e)
            {
                const auto d = Physics::Vec(t.vertices()[e].position)-Physics::Vec(center);
                local[e] = {(c*d.x-s*d.y)/Physics::scale,(-s*d.x-c*d.y)/Physics::scale};
                fragment.half.x = std::max(fragment.half.x,std::abs(local[e].x));
                fragment.half.y = std::max(fragment.half.y,std::abs(local[e].y));
            }
            // Polar second moment of a uniform triangle about the fragment centroid.
            const double m = density*t.area();
            fragment.mass += m;
            for (std::size_t e=0; e<3; ++e)
            {
                const auto a = local[e], b = local[(e+1)%3];
                fragment.inertia += m*(a.x*a.x+a.y*a.y+a.x*b.x+a.y*b.y)/6.;
                if (!mesh.neighbors(i)[e] && !t.cracked(e) && a!=b)
                    fragment.contour.push_back({a,b});
            }
        }
        // Merge straight boundary chains only at degree-two vertices.
        auto& edges=fragment.contour;
        for (std::size_t i=0; i<edges.size(); ++i)
        {
            for (;;)
            {
                const auto a=edges[i].a, b=edges[i].b;
                std::size_t next=edges.size();
                for (std::size_t j=0;j<edges.size();++j)
                    if (j!=i && (edges[j].a==b || edges[j].b==b))
                    {
                        if (next!=edges.size()) { next=edges.size(); break; }
                        next=j;
                    }
                if (next<=i || next==edges.size()) break;
                const auto end=edges[next].a==b?edges[next].b:edges[next].a;
                const auto u=b-a,v=end-b;
                if (u.x*v.x+u.y*v.y<=0 ||
                    std::abs(u.x*v.y-u.y*v.x)>1e-8*std::hypot(u.x+v.x,u.y+v.y)) break;
                edges[i].b=end;
                edges.erase(edges.begin()+next);
            }
        }
        fragment.fixed = anchored(mesh);
        fragment.angle = angle;
        fragment.friction = parent.friction;
        fragment.restitution = parent.restitution;
        if (!fragment.fixed)
        {
            const auto r = fragment.position-parent.position;
            fragment.velocity = parent.velocity + Physics::Vec{-r.y,r.x}*parent.omega;
            fragment.omega = parent.omega;
        }
        mesh.body = std::move(fragment);
    }

    static Destructible::Impact worldHit(const PhysObject& body,Destructible::Impact hit)
    {
        if (hit.local)
        {
            const double angle=body.rotation()*std::numbers::pi/180.;
            hit.point=body.pivot()+Destructible::rotate(hit.point,angle);
            hit.direction=Destructible::rotate(hit.direction,angle);
            hit.local=false;
        }
        return hit;
    }

    static void localize(const PhysObject& body,Destructible::Impact& hit)
    {
        const double angle=-body.rotation()*std::numbers::pi/180.;
        hit.point=Destructible::rotate(hit.point-body.pivot(),angle);
        hit.direction=Destructible::rotate(hit.direction,angle);
        hit.local=true;
    }

    static void collect(PhysObject& original, PhysObject::SplitResult& result, FractureSolver& solver)
    {
        if (result.detached.empty()) return;
        // A crack tip on a shared boundary belongs to the side it points into.
        for (auto& tip:solver.pending)
        {
            if (tip.owner!=&original) continue;
            const Point direction(std::cos(tip.angle),std::sin(tip.angle));
            const auto probe=tip.start+direction*std::min(.001f,tip.length*.5f);
            tip.owner=original.hitTest(probe)?&original:nullptr;
            for (const auto& part:result.detached)
            {
                if (!part->hitTest(probe)) continue;
                if (tip.owner) { tip.owner=nullptr; break; } // ambiguous seam
                tip.owner=part.get();
            }
        }
        std::erase_if(solver.pending,[](const auto& tip){return !tip.owner;});

        const auto parent = original.body;
        const auto base = original.destructible->baseY;
        if (base && !touchesBase(original,*base)) original.destructible->baseY.reset();
        for (auto& part : result.detached)
        {
            auto& component = part->destructible.emplace();
            if (base && touchesBase(*part,*base)) component.baseY = base;
        }
        if (parent)
        {
            double total = area(original);
            for (const auto& part : result.detached) total += area(*part);
            const double density = parent->mass/total;
            rebuild(original,*parent,density);
            original.body->id = parent->id;
            for (auto& part : result.detached) rebuild(*part,*parent,density);
        }
        auto queued=std::move(original.destructible->pending);
        original.destructible->pending.clear();
        for (auto hit:queued)
        {
            auto* owner=&original;
            const Point probe=hit.point+hit.direction*.001f;
            if (!original.hitTest(probe))
                for (auto& part:result.detached)
                    if (part->hitTest(probe)) { owner=part.get(); break; }
            localize(*owner,hit);
            owner->destructible->pending.push_back(hit);
        }
        for (auto& part : result.detached) Game::SpawnPhysObject(std::move(part));
    }

    static void advance(FractureSolver& solver)
    {
        auto& body = *solver.pending.front().owner;
        for (auto& hit:body.destructible->pending) hit=worldHit(body,hit);
        auto result = solver.advance(body,true);
        if (result.detached.empty())
            for (auto& hit:body.destructible->pending) localize(body,hit);
        collect(body,result,solver);
    }

public:
    // Store unfinished tips in their own part's frame between updates.
    static void transformTips(FractureSolver& solver,PhysObject& mesh,bool local)
    {
        const double angle=mesh.rotation()*std::numbers::pi/180.;
        for (auto& tip:solver.pending)
        {
            tip.start=local?Destructible::rotate(tip.start-mesh.pivot(),-angle):
                mesh.pivot()+Destructible::rotate(tip.start,angle);
            const float turn=float(local?-angle:angle);
            tip.angle+=turn;
            tip.axis+=turn;
            tip.normal+=turn;
            tip.owner=local?nullptr:&mesh;
        }
    }

    static std::optional<PhysObject::Stroke> nextCrack(const PhysObject& mesh)
    {
        if (!mesh.destructible || !mesh.destructible->solver ||
            !mesh.destructible->solver->active()) return {};
        const auto& tip=mesh.destructible->solver->pending.front();
        const double a=mesh.rotation()*std::numbers::pi/180.;
        const Point p=mesh.pivot()+Destructible::rotate(tip.start,a);
        return PhysObject::Stroke{p,p+Point(float(std::cos(tip.angle+a)),float(std::sin(tip.angle+a)))*tip.length};
    }

    static void ProcessImpacts(float dt)
    {
        // split constructs temporary meshes and fragments, mutating the live registry.
        const auto snapshot = Game::GetPhysObjects();
        for (auto* mesh : snapshot)
        {
            if (!mesh->destructible) continue;
            auto& component = *mesh->destructible;
            if (component.pending.empty() && (!component.solver || !component.solver->active())) continue;
            if (!component.solver) component.solver = std::make_shared<FractureSolver>();
            auto& solver = *component.solver;
            if (!solver.active())
            {
                component.source=worldHit(*mesh,component.pending.front());
                component.pending.pop_front();
                const auto& source=component.source;
                const FractureSolver::Sample sample{source.point,source.direction,1};
                solver.beginContact(*mesh,{&sample,1},source.energy,Game::config.seed);
                for (auto& tip : solver.pending) tip.owner = mesh;
                component.credit=1;
            }
            else transformTips(solver,*mesh,false);
            const auto hit=component.source;
            const auto before=Game::SpawnedObjects().size();
            component.credit=std::min(8.,component.credit+dt*120.);
            while (solver.active() && component.credit>=1)
            {
                component.credit-=1;
                advance(solver);
                if (Game::SpawnedObjects().size()!=before) break;
            }
            // A split replaces the optional component. Reacquire it before continuing.
            for (auto i=before;i<Game::SpawnedObjects().size();++i)
            {
                auto& part=*Game::SpawnedObjects()[i];
                auto owns=[&](const auto& tip){return tip.owner==&part;};
                if (std::none_of(solver.pending.begin(),solver.pending.end(),owns)) continue;
                auto child=std::make_shared<FractureSolver>(solver);
                std::erase_if(child->pending,[&](const auto& tip){return !owns(tip);});
                std::erase_if(solver.pending,owns);
                transformTips(*child,part,true);
                part.destructible->solver=std::move(child);
            }
            transformTips(solver,*mesh,true);
            if (hit.motionEnergy>0 && Game::SpawnedObjects().size()>before)
            {
                mesh->destructible->source.motionEnergy=0;
                // Only fixed targets need a release impulse. A dynamic parent
                // already received its impulse from the contact solver.
                std::vector<Physics::Body*> released;
                auto include=[&](PhysObject& part){
                    if (part.body && !part.body->fixed) released.push_back(&*part.body);
                };
                include(*mesh);
                for (auto i=before;i<Game::SpawnedObjects().size();++i)
                    include(*Game::SpawnedObjects()[i]);
                const Physics::Vec n{hit.direction.x,-hit.direction.y};
                const Physics::Vec p{hit.point.x/Physics::scale,
                    (Game::window_height-hit.point.y)/Physics::scale};
                double mass=0,inertia=0;
                for (auto* b:released)
                {
                    const auto r=p-b->position;
                    const double lever=r.x*n.y-r.y*n.x;
                    mass+=b->mass;
                    inertia+=b->mass+b->mass*b->mass*lever*lever/b->inertia;
                }
                if (mass>0)
                {
                    const double speed=std::min(hit.impulse/mass,std::sqrt(2*hit.motionEnergy/inertia));
                    for (auto* b:released) b->impulse(n*(speed*b->mass),p);
                }
            }
        }
    }

    static bool anchored(const PhysObject& body)
    {
        return body.destructible && body.destructible->baseY.has_value();
    }

    void Tick(float dt) override { update(dt); }
    bool active() const { return playback.active(); }
    std::size_t count() const { return playback.count(); }
    float remaining() const { return playback.remaining(); }
    void cancel() { playback.pending.clear(); elapsed=0; }

    bool begin(PhysObject& body,std::span<const FractureSolver::Sample> samples,float energy,unsigned seed)
    {
        if (active()) return false;
        if (!body.destructible) throw std::invalid_argument("Missing Destructible");
        elapsed=0;
        playback.beginContact(body,samples,energy,seed);
        for (auto& tip:playback.pending) tip.owner=&body;
        return active();
    }

    std::optional<PhysObject::Stroke> preview() const
    {
        if (!active() || !hasTarget()) return {};
        return playback.preview(*playback.pending.front().owner);
    }

    void step()
    {
        if (!active()) return;
        if (!hasTarget()) { cancel(); return; }
        advance(playback);
    }

    // Seconds from the game loop. Bound catch-up work after a long frame.
    bool update(float dt)
    {
        if (!active() || !std::isfinite(dt) || dt<=0) return false;
        constexpr float interval=0.022f;
        elapsed+=std::min(dt,4*interval);
        bool changed=false;
        while (active() && elapsed>=interval)
        {
            elapsed-=interval;
            step();
            changed=true;
        }
        return changed;
    }

    std::size_t cut(Point from,Point to)
    {
        const auto bodies=Game::GetPhysObjects();
        std::size_t rejected=0;
        for (std::size_t i=0;i<bodies.size();++i)
        {
            auto& body=*bodies[i];
            if (!body.destructible) continue;
            auto result=body.split(from,to);
            if (result.status==Status::TooSmall) ++rejected;
            collect(body,result,playback);
        }
        return rejected;
    }
};
