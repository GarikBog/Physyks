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
    static constexpr double unitsPerJoule=.08;
    static float minimumEnergy(const FractureMaterial& material)
    {
        return 4.f+30.f*material.hardness;
    }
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
        float normal;
        PhysObject* owner=nullptr;
        unsigned crossings=0;
        bool initial=false;
    };
    enum class Event { Travel, Stop, Crossing };
    struct Segment { Point end; Event event; float sine=0; };
    void crossCrack(const Segment& segment,const Tip& tip);
    FractureMaterial mat;
    std::deque<Tip> pending;
    std::mt19937 rng;
    std::size_t cuts=0;
    float threshold() const { return minimumEnergy(mat); }
    Segment nextSegment(const PhysObject& body) const;
    Segment trace(const PhysObject& body, Point start, Point end) const;
    float normal=0;
    float costPerPixel(float angle) const
    {
        const float cost=mat.toughness>0?
            float(mat.toughness*mat.thickness*unitsPerJoule/Physics::scale):.32f+.55f*mat.strength;
        const float cosine=std::cos(angle-normal);
        return cost*(1+mat.normalResistance*cosine*cosine);
    }
    void enqueue(Point start, float angle, float axis, float energy, unsigned age);
    void startFan(const PhysObject& body,const Sample& sample,float energy);
    void branch(Point end, const Tip& tip);
};
