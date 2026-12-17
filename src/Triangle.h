#ifndef TRIANGLE
#define TRIANGLE

#include "DrawableObject.h"

#include <array>
#include <memory>
#include <vector>

class PhysObject;

class Triangle final : public IDrawableObject
{
public:
    using Point = sf::Vector2f;
    using Vertices = std::array<sf::Vertex, 3>;
    using Texture = std::shared_ptr<const sf::Texture>;

    // SFML texture coordinates are in pixels.
    explicit Triangle(Vertices vertices, Texture texture = {});
    Triangle(Point a, Point b, Point c, Texture texture = {});
    Triangle(const Triangle&) = delete;
    Triangle& operator=(const Triangle&) = delete;

    const Vertices& vertices() const { return vertices_; }
    const Texture& texture() const { return texture_; }
    double area() const;
    static double area(const Vertices& vertices);
    static bool valid(const Vertices& vertices);
    bool contains(Point p) const;
    bool onEdge(std::size_t edge, Point p, double eps) const;
    std::vector<Point> clip(Point from, Point to, double eps) const;

    // Insert the cut tips in order. A local fracture accepts only interior tips.
    std::vector<Vertices> subdivide(const std::vector<Point>& tips, double eps,
                                   bool interiorOnly = false) const;

    bool cracked(std::size_t edge) const { return cracks_.at(edge); }
    void Draw(sf::RenderWindow& window) override;

private:
    friend class PhysObject;
    Vertices vertices_;
    Texture texture_;
    // Edge i runs from vertex i to vertex (i + 1) % 3.
    std::array<bool, 3> cracks_{};
};

#endif // !TRIANGLE
