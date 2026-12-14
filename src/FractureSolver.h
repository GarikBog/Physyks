#pragma once
#include "Config.h"
#include "PhysObject.h"
#include <random>

class FractureSolver
{
public:
    using Point = PhysObject::Point;
    struct Impact { Point origin; Point direction; float energy; };
    void begin(const PhysObject& body, Impact impact, FractureMaterial material, unsigned seed);
    PhysObject::SplitResult step(PhysObject& body);
    bool active() const { return !pending.empty(); }
    std::size_t count() const { return cuts; }
    float remaining() const;
    std::optional<PhysObject::Stroke> preview(const PhysObject& body) const;
private:
    struct Tip { Point start; float angle, energy; };
    struct Segment { Point end; bool stop; };
    FractureMaterial mat;
    std::vector<Tip> pending;
    std::mt19937 rng;
    std::size_t cuts=0;
    float threshold() const { return 4.f+30.f*mat.hardness; }
    Segment nextSegment(const PhysObject& body) const;
    Segment trace(const PhysObject& body, Point start, Point end) const;
    void branch(Point end, const Tip& tip);
};
