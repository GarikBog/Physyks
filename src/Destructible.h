#pragma once
#include <SFML/System/Vector2.hpp>
#include <cmath>
#include <deque>
#include <optional>
#include <memory>

class FractureSolver;

class Destructible
{
public:
    std::optional<float> baseY;
    struct Impact
    {
        sf::Vector2f point, direction;
        float energy;
        double impulse=0, motionEnergy=0;
        bool local=false;
    };

    // Screen coordinates, inward direction, fracture model units.
    bool Hit(sf::Vector2f point, sf::Vector2f direction, float energy)
    {
        const float length = std::hypot(direction.x, direction.y);
        if (!(length > 0 && energy > 0) || !std::isfinite(length) ||
            !std::isfinite(energy) || !std::isfinite(point.x) || !std::isfinite(point.y))
            return false;
        pending.push_back({point, direction / length, energy});
        return true;
    }

    static sf::Vector2f rotate(sf::Vector2f v,double angle)
    {
        const float c=float(std::cos(angle)),s=float(std::sin(angle));
        return {c*v.x-s*v.y,s*v.x+c*v.y};
    }

    void contact(sf::Vector2f point,sf::Vector2f direction,float energy,
                 sf::Vector2f center,double angle,double impulse,double motionEnergy)
    {
        if (!Hit(rotate(point-center,angle),rotate(direction,angle),energy)) return;
        auto& hit=pending.back();
        hit.local=true;
        hit.impulse=impulse;
        hit.motionEnergy=motionEnergy;
    }

private:
    friend class DestructionSystem;
    std::deque<Impact> pending;
    Impact source{};
    double credit=0;
    // Keep solver address stable when split replaces the retained mesh.
    std::shared_ptr<FractureSolver> solver;
};
