#include "Triangle.h"
#include "Config.h"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace
{
    Triangle::Vertices withUV(Triangle::Point a, Triangle::Point b, Triangle::Point c,
                              const Triangle::Texture& texture)
    {
        const auto size = texture ? sf::Vector2f(texture->getSize()) : sf::Vector2f{};
        return {sf::Vertex(a, sf::Vector2f{0.f, 0.f}), sf::Vertex(b, sf::Vector2f{size.x, 0.f}),
                sf::Vertex(c, sf::Vector2f{0.f, size.y})};
    }
}

Triangle::Triangle(Vertices vertices, Texture texture)
    : vertices_(vertices), texture_(std::move(texture))
{
    if (!valid(vertices_))
        throw std::invalid_argument("Triangle must be finite and exceed minTriangleArea");
}

Triangle::Triangle(Point a, Point b, Point c, Texture texture)
    : Triangle(withUV(a, b, c, texture), texture)
{
}

double Triangle::area(const Vertices& vertices)
{
    const auto a = vertices[0].position, b = vertices[1].position, c = vertices[2].position;
    return 0.5 * std::abs((double(b.x) - a.x) * (double(c.y) - a.y)
                        - (double(b.y) - a.y) * (double(c.x) - a.x));
}

double Triangle::area() const
{
    return area(vertices_);
}

bool Triangle::valid(const Vertices& vertices)
{
    const double value = area(vertices);
    return std::isfinite(value) && value > Game::config.minTriangleArea;
}

void Triangle::Draw(sf::RenderWindow& window)
{
    sf::RenderStates states;
    states.texture = texture_.get();
    window.draw(vertices_.data(), vertices_.size(), sf::Triangles, states);

    const sf::Color crackColor(230, 64, 34);
    for (std::size_t i = 0; i < 3; ++i)
    {
        if (!cracks_[i])
            continue;
        const sf::Vertex line[] = {
            {vertices_[i].position, crackColor},
            {vertices_[(i + 1) % 3].position, crackColor}
        };
        window.draw(line, 2, sf::Lines);
    }
}
