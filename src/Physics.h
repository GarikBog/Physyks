#pragma once

#include <SFML/Graphics.hpp>
#include <functional>
#include <iosfwd>
#include <vector>

namespace Physics
{
    using Vec = sf::Vector2<double>;
    // SI, positive Y up. Only the mesh adapter uses pixels.
    constexpr double scale = 40.;
    sf::Vector2f screen(Vec p);

    struct Body
    {
        unsigned id = 0;
        Vec position{}, velocity{}, force{}, half{};
        double angle = 0, omega = 0, torque = 0;
        double radius = 0, mass = 0, inertia = 0;
        double restitution = .35, friction = .5;
        bool fixed = false;
        static Body sphere(Vec center, double radius, double density);
        static Body box(Vec center, Vec size, double mass);
        void addForce(Vec f, Vec point);
        void impulse(Vec j, Vec point);
        double kinetic() const;
        double inverseMass() const { return fixed ? 0 : 1 / mass; }
        double inverseInertia() const { return fixed ? 0 : 1 / inertia; }
    };

    struct Impact
    {
        unsigned a, b;
        Vec point, normal; // From a towards b
        double loss;
    };

    struct World
    {
        double gravity = 9.81, airDensity = 1.225, drag = .47, ground = 0;
        Vec wind{};
        double time = 0, accumulator = 0, airLoss = 0, impactLoss = 0, frictionLoss = 0;
        double step = 1. / 240., maxSubstep = 1. / 240.;
        std::vector<Vec> contacts;
        std::vector<Impact> impacts;
        // External springs and damage use the same substep as free bodies.
        std::function<void(double)> forces, afterContacts;
        void advance(const std::vector<Body*>& bodies, double elapsed);
        void draw(sf::RenderWindow& window, const std::vector<Body*>& bodies) const;
        void exportState(std::ostream& out, const std::vector<Body*>& bodies) const;
    };
}