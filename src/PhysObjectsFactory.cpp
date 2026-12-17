#include "PhysObjectsFactory.h"

#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace
{
    void checkSize(float size)
    {
        if (!std::isfinite(size) || size <= 0.f)
            throw std::invalid_argument("Shape dimensions must be finite and positive");
    }
}

namespace PhysObjectsFactory
{
    PhysObject GetBall(float radius, Material material)
    {
        checkSize(radius);
        constexpr std::size_t quarter = 8;
        std::array<sf::Vertex, 4 * quarter> rim;
        const sf::Vector2f uvCenter = material.texture
            ? sf::Vector2f(material.texture->getSize()) / 2.f : sf::Vector2f{radius, radius};
        const sf::Vector2f uvScale = uvCenter / radius;
        const sf::Vertex center({0.f, 0.f}, uvCenter);

        // Rotate a single quadrant to keep opposite vertices exactly symmetric.
        for (std::size_t i = 0; i < quarter; ++i)
        {
            const double angle = std::numbers::pi * i / (2 * quarter);
            sf::Vector2f p{float(radius * std::cos(angle)), float(radius * std::sin(angle))};
            for (std::size_t j = i; j < rim.size(); j += quarter)
            {
                const sf::Vector2f uvOffset{p.x * uvScale.x, p.y * uvScale.y};
                rim[j] = sf::Vertex(p, uvCenter + uvOffset);
                p = {-p.y, p.x};
            }
        }

        std::vector<Triangle::Vertices> mesh;
        mesh.reserve(rim.size());
        for (std::size_t i = 0; i < rim.size(); ++i)
            mesh.push_back({center, rim[i], rim[(i + 1) % rim.size()]});
        return PhysObject(mesh, {}, material);
    }

    PhysObject GetRect(float width, float height, Material material)
    {
        checkSize(width);
        checkSize(height);
        const float x = width / 2.f;
        const float y = height / 2.f;
        const sf::Vector2f uvSize = material.texture
            ? sf::Vector2f(material.texture->getSize()) : sf::Vector2f{width, height};
        const sf::Vertex a({-x, -y}, sf::Vector2f{0.f, 0.f});
        const sf::Vertex b({ x, -y}, sf::Vector2f{uvSize.x, 0.f});
        const sf::Vertex c({ x,  y}, uvSize);
        const sf::Vertex d({-x,  y}, sf::Vector2f{0.f, uvSize.y});
        return PhysObject({{a, b, c}, {a, c, d}}, {}, material);
    }
}
