#pragma once
#include "Config.h"
#include <span>
#include "PhysObject.h"
#include <deque>
#include <random>

class FractureSolver
{
public:
    using Point = PhysObject::Point;
    struct Impact { Point origin; Point direction; float energy; };
    void begin(const PhysObject& body, Impact impact, FractureMaterial material, unsigned seed);
    struct Sample { Point position, direction; float weight; };
    void beginContact(const PhysObject& body, std::span<const Sample> samples, float energy, unsigned seed);
    PhysObject::SplitResult step(PhysObject& body);
    bool active() const { return !pending.empty(); }
    std::size_t count() const { return cuts; }
    float remaining() const;
    std::optional<PhysObject::Stroke> preview(const PhysObject& body) const;
private:
    friend class DestructionSystem;
    PhysObject::SplitResult advance(PhysObject& body, bool managed);
    struct Tip
    {
        Point start;
        float angle, axis, energy, length;
        unsigned age;
        PhysObject* owner=nullptr;
    };
    struct Segment { Point end; bool stop; };
    FractureMaterial mat;
    std::deque<Tip> pending;
    std::mt19937 rng;
    std::size_t cuts=0;
    float threshold() const { return 4.f+30.f*mat.hardness; }
    Segment nextSegment(const PhysObject& body) const;
    Segment trace(const PhysObject& body, Point start, Point end) const;
    float costPerPixel() const { return 0.32f + 0.55f * mat.strength; }
    void enqueue(Point start, float angle, float axis, float energy, unsigned age);
    void branch(Point end, const Tip& tip);
};
