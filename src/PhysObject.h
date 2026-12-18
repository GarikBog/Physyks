#ifndef PHYS_OBJECT
#define PHYS_OBJECT

#include "Config.h"
#include "ITickableObject.h"
#include "Triangle.h"
#include "ITickableObject.h"
#include "Physics.h"

#include <optional>
#include <vector>

class PhysObject : public ITickableObject
{
public:
    using Point = Triangle::Point;
    using Neighbors = std::array<std::optional<std::size_t>, 3>;
    struct SplitResult;

    // Connected mesh with matching shared edges, in the same coordinates as Draw.
    explicit PhysObject(const std::vector<Triangle::Vertices>& mesh, Triangle::Texture texture = {},
                        Material material = Game::config.material);
    const Material& material() const { return material_; }
    std::size_t size() const { return triangles_.size(); }
    const Triangle& triangle(std::size_t index) const { return *triangles_.at(index); }
    const Neighbors& neighbors(std::size_t index) const { return graph_.at(index); }

    // The pivot starts at the area centroid. All positions are in world coordinates.
    Point pivot() const { return pivot_; }
    void setPivot(Point point);        // Change the rotation center without moving the mesh.
    void setPosition(Point position);  // Translate the mesh so its pivot reaches position.
    void move(Point delta) { setPosition(pivot_ + delta); }

    // Degrees, clockwise with SFML's downward Y axis.
    double rotation() const { return rotation_; }
    void setRotation(double degrees);
    void rotate(double degrees) { setRotation(rotation_ + degrees); }

    std::optional<std::size_t> hitTest(Point p) const;
    struct Stroke { Point from, to; };
    // Ordered pieces of the finite stroke inside this mesh.
    std::vector<Stroke> clippedStroke(Point start, Point end) const;
    // Replacement faces for a local gesture or the crossed faces on outside entry.
    std::vector<Triangle::Vertices> fracturePreview(Point start, Point end) const;
    [[nodiscard]] SplitResult fracture(Point start, Point end);
    [[nodiscard]] SplitResult fracture(Point p);
    // The largest component stays here. The caller owns the detached objects.
    [[nodiscard]] SplitResult split(Point from, Point to);

    // Geometry-only objects stay outside the solver until explicitly activated.
    std::optional<Physics::Body> body;
    void Tick(float TimeDelta) override;

private:
    struct Plan;
    Plan planCut(Point from, Point to, bool local) const;
    SplitResult apply(Plan plan);
    double tolerance() const;
    PhysObject() = default;

    Point centroid() const;
    void cacheLocalPositions();
    void updateWorldPositions();

    Point pivot_{};
    bool customPivot_ = false;
    double rotation_ = 0;
    std::vector<std::array<sf::Vector2<double>, 3>> localPositions_;
    Material material_;
    std::vector<std::unique_ptr<Triangle>> triangles_;
    std::vector<Neighbors> graph_;
};

struct PhysObject::SplitResult
{
    enum class Status { NoChange, Cut, TooSmall };
    Status status = Status::NoChange;
    std::vector<std::unique_ptr<PhysObject>> detached;
};

#endif // !PHYS_OBJECT
