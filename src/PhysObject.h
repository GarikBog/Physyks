#pragma once

#include "Triangle.h"

#include <optional>
#include <vector>

class PhysObject
{
public:
    using Point = Triangle::Point;
    using Neighbors = std::array<std::optional<std::size_t>, 3>;
    struct SplitResult;

    // Connected mesh with matching shared edges, in the same coordinates as Draw.
    explicit PhysObject(const std::vector<Triangle::Vertices>& mesh, Triangle::Texture texture = {});
    std::size_t size() const { return triangles_.size(); }
    const Triangle& triangle(std::size_t index) const { return *triangles_.at(index); }
    const Neighbors& neighbors(std::size_t index) const { return graph_.at(index); }

<<<<<<< Updated upstream
    // Keep the largest component here. The caller owns all detached objects.
    [[nodiscard]] SplitResult split(Point from, Point to);

private:
=======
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

private:
    struct Plan;
    Plan planCut(Point from, Point to, bool local) const;
    SplitResult apply(Plan plan);
    double tolerance() const;
>>>>>>> Stashed changes
    PhysObject() = default;
    std::vector<std::unique_ptr<Triangle>> triangles_;
    std::vector<Neighbors> graph_;
};

struct PhysObject::SplitResult
{
    enum class Status { NoChange, Cut, TooSmall };
    Status status = Status::NoChange;
    std::vector<std::unique_ptr<PhysObject>> detached;
};
