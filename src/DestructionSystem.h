#pragma once

#include "FractureSolver.h"
#include <numbers>
#include "ITickableObject.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>

// Owns mesh objects. Addresses stay stable until clear(). One impact at a time.
class DestructionSystem : public ITickableObject
{
    using Point = PhysObject::Point;
    using Status = PhysObject::SplitResult::Status;
    std::vector<std::unique_ptr<PhysObject>> bodies;
    std::unordered_map<const PhysObject*,float> bases;
    FractureSolver solver;
    float elapsed=0;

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

    void rebuild(PhysObject& mesh, const Physics::Body& parent, double density)
    {
        const auto center = mesh.pivot();
        const double angle = -mesh.rotation()*std::numbers::pi/180.;
        const double c = std::cos(angle), s = std::sin(angle);
        Physics::Vec half{};
        for (std::size_t i=0; i<mesh.size(); ++i)
            for (const auto& v : mesh.triangle(i).vertices())
            {
                const auto d = v.position-center;
                half.x = std::max(half.x,std::abs(c*d.x-s*d.y));
                half.y = std::max(half.y,std::abs(s*d.x+c*d.y));
            }
        // Approximate irregular fragments with smaller boxes to limit overlap.
        const double fill = std::sqrt(area(mesh)/(4*half.x*half.y));
        auto box = Physics::Body::box({center.x/Physics::scale,
            (Game::window_height-center.y)/Physics::scale},
            half*(2*fill/Physics::scale),density*area(mesh));
        box.fixed = anchored(mesh);
        box.angle = angle;
        box.friction = parent.friction;
        box.restitution = parent.restitution;
        if (!box.fixed)
        {
            const auto r = box.position-parent.position;
            box.velocity = parent.velocity + Physics::Vec{-r.y,r.x}*parent.omega;
            box.omega = parent.omega;
        }
        mesh.body = box;
    }

    void collect(PhysObject& original, PhysObject::SplitResult& result)
    {
        if (result.detached.empty()) return;
        // A crack tip on a shared boundary belongs to the side it points into.
        for (auto& tip:solver.pending)
        {
            if (tip.owner!=&original) continue;
            const Point direction(std::cos(tip.angle),std::sin(tip.angle));
            const auto probe=tip.start+direction*std::min(0.01f,tip.length*0.5f);
            if (original.hitTest(probe)) continue;
            tip.owner=nullptr;
            for (const auto& part:result.detached)
                if (part->hitTest(probe)) { tip.owner=part.get(); break; }
        }
        std::erase_if(solver.pending,[](const auto& tip){return !tip.owner;});

        const auto parent = original.body;
        const auto first = bodies.size();
        const auto base=bases.extract(&original);
        for (auto& part:result.detached)
            add(std::move(part),base.empty() ? std::nullopt : std::optional<float>(base.mapped()));
        if (!base.empty() && touchesBase(original,base.mapped()))
            bases.emplace(&original,base.mapped());
        if (parent)
        {
            double total = area(original);
            for (auto i=first; i<bodies.size(); ++i) total += area(*bodies[i]);
            const double density = parent->mass/total;
            rebuild(original,*parent,density);
            original.body->id = parent->id;
            for (auto i=first; i<bodies.size(); ++i) rebuild(*bodies[i],*parent,density);
        }
    }

public:
    void Tick(float dt) override
    {
        if (active()) { update(dt); return; }
        // Finish each physical cut before the next integration moves its tips.
        const auto count = bodies.size();
        for (std::size_t i=0; i<count; ++i)
        {
            auto& mesh = *bodies[i];
            if (!mesh.destructible || mesh.destructible->pending.empty()) continue;
            if (mesh.body) mesh.Tick(0);
            const auto hit = mesh.destructible->pending.front();
            mesh.destructible->pending.pop_front();
            const FractureSolver::Sample sample{hit.point,hit.direction,1};
            begin(mesh,{&sample,1},hit.energy,Game::config.seed);
            while (active()) step();
        }
    }

    const auto& pieces() const { return bodies; }
    bool anchored(const PhysObject& body) const { return bases.contains(&body); }
    bool active() const { return solver.active(); }
    std::size_t count() const { return solver.count(); }
    float remaining() const { return solver.remaining(); }
    void cancel() { solver.pending.clear(); elapsed=0; }
    void clear() { cancel(); solver=FractureSolver{}; bases.clear(); bodies.clear(); }

    PhysObject& add(std::unique_ptr<PhysObject> body, std::optional<float> baseY={})
    {
        if (!body) throw std::invalid_argument("Missing body");
        if (!body->destructible) body->destructible.emplace();
        auto& obj=*bodies.emplace_back(std::move(body));
        if (baseY && touchesBase(obj,*baseY)) bases.emplace(&obj,*baseY);
        return obj;
    }

    bool begin(PhysObject& body,std::span<const FractureSolver::Sample> samples,float energy,unsigned seed)
    {
        if (active()) return false;
        if (std::none_of(bodies.begin(),bodies.end(),[&](const auto& p){return p.get()==&body;}))
            throw std::invalid_argument("Body not owned by destruction system");
        elapsed=0;
        solver.beginContact(body,samples,energy,seed);
        for (auto& tip:solver.pending) tip.owner=&body;
        return active();
    }

    std::optional<PhysObject::Stroke> preview() const
    {
        if (!active()) return {};
        return solver.preview(*solver.pending.front().owner);
    }

    void step()
    {
        if (!active()) return;
        auto& body=*solver.pending.front().owner;
        auto result=solver.advance(body,true);
        collect(body,result);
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
        const auto n=bodies.size();
        std::size_t rejected=0;
        for (std::size_t i=0;i<n;++i)
        {
            auto& body=*bodies[i];
            auto result=body.split(from,to);
            if (result.status==Status::TooSmall) ++rejected;
            collect(body,result);
        }
        return rejected;
    }
};
