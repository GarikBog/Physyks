#include "Triangle.h"
#include "Config.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <stdexcept>
#include <utility>

namespace
{
    using Point = Triangle::Point;
    using Vertices = Triangle::Vertices;

    double side(Point a, Point b, Point p)
    {
        return (double(b.x) - a.x) * (double(p.y) - a.y)
             - (double(b.y) - a.y) * (double(p.x) - a.x);
    }

    double distance(Point a, Point b)
    {
        return std::hypot(double(a.x) - b.x, double(a.y) - b.y);
    }

    // Always use the same endpoint order on both sides of a shared edge.
    Point intersection(Point a, Point b, Point from, Point to)
    {
        if (std::tie(b.x, b.y) < std::tie(a.x, a.y)) std::swap(a, b);
        const double x = side(from, to, a), y = side(from, to, b);
        const double t = x / (x - y);
        return {float(a.x + t * (double(b.x) - a.x)),
                float(a.y + t * (double(b.y) - a.y))};
    }

    sf::Vertex interpolate(const Vertices& v, Point p)
    {
        const auto a = v[0].position, b = v[1].position, c = v[2].position;
        const double determinant = side(a, b, c);
        const double u = side(b, c, p) / determinant;
        const double w = side(c, a, p) / determinant;
        const double z = 1 - u - w;
        const auto blend = [&](double x, double y, double k) { return u*x + w*y + z*k; };
        const auto channel = [&](sf::Uint8 sf::Color::*field)
        {
            return sf::Uint8(std::clamp(std::lround(blend(v[0].color.*field, v[1].color.*field,
                                                         v[2].color.*field)), 0L, 255L));
        };
        return {p, {channel(&sf::Color::r), channel(&sf::Color::g),
                    channel(&sf::Color::b), channel(&sf::Color::a)},
                {float(blend(v[0].texCoords.x, v[1].texCoords.x, v[2].texCoords.x)),
                 float(blend(v[0].texCoords.y, v[1].texCoords.y, v[2].texCoords.y))}};
    }

    std::vector<Vertices> insert(const Vertices& v, const sf::Vertex& tip, double eps)
    {
        const double sign = side(v[0].position, v[1].position, v[2].position) > 0 ? 1 : -1;
        std::vector<Vertices> children;
        for (std::size_t i = 0; i < 3; ++i)
        {
            const auto& a = v[i];
            const auto& b = v[(i + 1) % 3];
            if (tip.position == a.position) return {};
            const double s = sign * side(a.position, b.position, tip.position);
            const double limit = eps * distance(a.position, b.position);
            if (s < -limit) return {};
            if (s > limit) children.push_back({tip, a, b});
        }
        return children;
    }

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
    return 0.5 * std::abs(side(vertices[0].position, vertices[1].position, vertices[2].position));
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

bool Triangle::contains(Point p) const
{
    const auto a = vertices_[0].position, b = vertices_[1].position, c = vertices_[2].position;
    const double x = side(a, b, p), y = side(b, c, p), z = side(c, a, p);
    return (x >= 0 && y >= 0 && z >= 0) || (x <= 0 && y <= 0 && z <= 0);
}

bool Triangle::onEdge(std::size_t edge, Point p, double eps) const
{
    const auto a = vertices_.at(edge).position, b = vertices_[(edge + 1) % 3].position;
    return std::abs(side(a,b,p)) <= eps * distance(a,b) &&
           p.x >= std::min(a.x,b.x) - eps && p.x <= std::max(a.x,b.x) + eps &&
           p.y >= std::min(a.y,b.y) - eps && p.y <= std::max(a.y,b.y) + eps;
}

std::vector<Triangle::Point> Triangle::clip(Point from, Point to, double eps) const
{
    const auto& v = vertices_;
    std::vector<Point> hits;
    auto add = [&](Point p)
    {
        for (const auto& vertex : v)
            if (distance(p, vertex.position) <= eps) p = vertex.position;
        for (auto q : hits)
            if (distance(p, q) <= eps) return;
        hits.push_back(p);
    };

    const double length = distance(from, to);
    const double sign = side(v[0].position, v[1].position, v[2].position) > 0 ? 1 : -1;
    bool insideFrom = true, insideTo = true;
    for (std::size_t i = 0; i < 3; ++i)
    {
        const Point a = v[i].position, b = v[(i + 1) % 3].position;
        const double tolerance = eps * distance(a, b);
        const double f = sign * side(a, b, from), t = sign * side(a, b, to);
        insideFrom &= f >= -tolerance;
        insideTo &= t >= -tolerance;

        const double sa = side(from, to, a), sb = side(from, to, b);
        if (std::abs(sa) <= eps * length &&
            a.x >= std::min(from.x, to.x) - eps && a.x <= std::max(from.x, to.x) + eps &&
            a.y >= std::min(from.y, to.y) - eps && a.y <= std::max(from.y, to.y) + eps)
            add(a);

        if (std::abs(sa) > eps * length && std::abs(sb) > eps * length &&
            ((f > tolerance && t < -tolerance) || (t > tolerance && f < -tolerance)) &&
            ((sa < 0 && sb > 0) || (sa > 0 && sb < 0)))
            add(intersection(a, b, from, to));
    }
    if (insideFrom) add(from);
    if (insideTo) add(to);
    return hits;
}

std::vector<Triangle::Vertices> Triangle::subdivide(const std::vector<Point>& tips,
                                                    double eps, bool interiorOnly) const
{
    std::vector<Vertices> faces{vertices_};
    for (Point p : tips)
    {
        const auto tip = interpolate(vertices_, p);
        std::vector<Vertices> next;
        for (const auto& face : faces)
        {
            auto children = insert(face, tip, eps);
            if (interiorOnly && (children.size() != 3 || !std::ranges::all_of(children, valid)))
                children.clear();
            if (children.empty()) next.push_back(face);
            else next.insert(next.end(), children.begin(), children.end());
        }
        if (interiorOnly && faces.size() == 1 && next.size() != 3) return {};
        faces.swap(next);
    }
    if (faces.size() == 1) return faces;

    double sum = 0, perimeter = 0;
    for (const auto& face : faces)
    {
        if (!valid(face)) return {};
        sum += area(face);
    }
    for (std::size_t i = 0; i < 3; ++i)
        perimeter += distance(vertices_[i].position, vertices_[(i + 1) % 3].position);
    if (std::abs(sum - area()) > eps * perimeter) return {};
    return faces;
}
