#pragma once
#include <SFML/System/Vector2.hpp>
#include <cmath>
#include <deque>

class Destructible
{
public:
    struct Impact
    {
        sf::Vector2f point, direction;
        float energy;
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

private:
    friend class DestructionSystem;
    std::deque<Impact> pending;
};
