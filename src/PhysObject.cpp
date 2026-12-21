#include "PhysObject.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace
{
    using Point = Triangle::Point;
    using Index = std::size_t;
    using Graph = std::vector<PhysObject::Neighbors>;
    using Edge = std::array<float, 4>;
    using Status = PhysObject::SplitResult::Status;
    constexpr Index noIndex = std::numeric_limits<Index>::max();

    using Vector = sf::Vector2<double>;

    void checkPoint(Point p)
    {
        if (!std::isfinite(p.x) || !std::isfinite(p.y))
            throw std::invalid_argument("Position must be finite");
    }

    struct Rotation
    {
        explicit Rotation(double degrees)
        {
            const double radians = degrees * std::numbers::pi / 180.0;
            c = std::cos(radians);
            s = std::sin(radians);
        }

        Vector operator()(Vector v) const
        {
            return {c * v.x - s * v.y, s * v.x + c * v.y};
        }

        double c, s;
    };

    Edge edgeKey(Point a, Point b)
    {
        if (std::tie(b.x, b.y) < std::tie(a.x, a.y)) std::swap(a, b);
        return {a.x, a.y, b.x, b.y};
    }

    double distance(Point a, Point b)
    {
        return std::hypot(double(a.x) - b.x, double(a.y) - b.y);
    }

    // Temporary geometry has no draw registration. Only apply() makes live triangles.
    enum class Seam { Intact, Old, New };
    struct Face
    {
        Triangle::Vertices vertices;
        Index original = noIndex;
        std::array<Seam, 3> seams{};
    };

    // Match geometric neighbors, including the two sides of each crack.
    Graph adjacency(const std::vector<Face>& faces)
    {
        Graph links(faces.size());
        std::map<Edge, std::pair<Index, Index>> edges;
        for (Index i = 0; i < faces.size(); ++i)
        {
            const auto& v = faces[i].vertices;
            for (Index e = 0; e < 3; ++e)
            {
                const auto key = edgeKey(v[e].position, v[(e+1)%3].position);
                auto [it, first] = edges.try_emplace(key, i, e);
                if (first) continue;
                const auto [j, f] = it->second;
                if (links[j][f]) throw std::invalid_argument("Non-manifold edge");
                links[i][e] = j;
                links[j][f] = i;
            }
        }
        return links;
    }

    std::vector<std::vector<Index>> components(const Graph& graph)
    {
        std::vector<std::vector<Index>> groups;
        std::vector<bool> visited(graph.size());
        for (Index i = 0; i < graph.size(); ++i)
        {
            if (visited[i]) continue;
            visited[i] = true;
            auto& group = groups.emplace_back();
            group.push_back(i);
            for (Index k = 0; k < group.size(); ++k)
            {
                for (auto neighbor : graph[group[k]])
                {
                    if (!neighbor || visited[*neighbor]) continue;
                    visited[*neighbor] = true;
                    group.push_back(*neighbor);
                }
            }
        }
        return groups;
    }
}

struct PhysObject::Plan
{
    Status status = Status::NoChange;
    std::vector<Face> faces;
    Graph links;
};

PhysObject::PhysObject(const std::vector<Triangle::Vertices>& mesh, Triangle::Texture texture,
                       Material material)
    : material_(std::move(material))
{
    if (texture) material_.texture = std::move(texture);
    std::vector<Face> faces;
    for (const auto& vertices : mesh)
    {
        triangles_.push_back(std::make_unique<Triangle>(vertices, material_.texture));
        faces.push_back({vertices});
    }
    graph_ = adjacency(faces);
    if (components(graph_).size() != 1)
        throw std::invalid_argument("Initial mesh must be connected by shared edges");
    pivot_ = centroid();
    cacheLocalPositions();
}

PhysObject::Point PhysObject::centroid() const
{
    Vector weightedSum{};
    double totalArea = 0;
    for (const auto& t : triangles_)
    {
        const double area = t->area();
        const auto& v = t->vertices();
        weightedSum += (Vector(v[0].position) + Vector(v[1].position) + Vector(v[2].position)) * area;
        totalArea += area;
    }
    return Point(weightedSum / (3.0 * totalArea));
}

// Only a new mesh or a new pivot changes the local coordinates.
void PhysObject::cacheLocalPositions()
{
    const Rotation inverse(-rotation_);
    localPositions_.resize(size());
    for (Index i = 0; i < size(); ++i)
        for (Index j = 0; j < 3; ++j)
            localPositions_[i][j] = inverse(Vector(triangle(i).vertices()[j].position) - Vector(pivot_));
}

// Recompute from the local mesh to avoid accumulating rounding errors each frame.
void PhysObject::updateWorldPositions()
{
    const Rotation rotatePoint(rotation_);
    for (Index i = 0; i < size(); ++i)
        for (Index j = 0; j < 3; ++j)
            triangles_[i]->vertices_[j].position = Point(Vector(pivot_) + rotatePoint(localPositions_[i][j]));
}

void PhysObject::setPivot(Point point)
{
    checkPoint(point);
    pivot_ = point;
    customPivot_ = true;
    cacheLocalPositions();
}

void PhysObject::setPosition(Point position)
{
    checkPoint(position);
    pivot_ = position;
    updateWorldPositions();
}

void PhysObject::setRotation(double degrees)
{
    if (!std::isfinite(degrees))
        throw std::invalid_argument("Rotation must be finite");
    rotation_ = std::fmod(degrees, 360.0);
    if (rotation_ < 0) rotation_ += 360.0;
    updateWorldPositions();
}

std::optional<std::size_t> PhysObject::hitTest(Point p) const
{
    if (!std::isfinite(p.x) || !std::isfinite(p.y)) return {};
    for (Index i = 0; i < size(); ++i)
        if (triangle(i).contains(p)) return i;
    return {};
}

double PhysObject::tolerance() const
{
    float scale = 1.f;
    for (const auto& triangle : triangles_)
        for (const auto& v : triangle->vertices())
            scale = std::max({scale, std::abs(v.position.x), std::abs(v.position.y)});
    return 2.0 * std::numeric_limits<float>::epsilon() * scale;
}

std::vector<PhysObject::Stroke> PhysObject::clippedStroke(Point start, Point end) const
{
    std::vector<Stroke> spans;
    const double eps = tolerance();
    if (!std::isfinite(distance(start,end)) || distance(start,end) <= eps) return spans;
    for (Index i = 0; i < size(); ++i)
    {
        const auto& t = triangle(i);
        auto hits = t.clip(start, end, eps);
        if (hits.size() != 2) continue;
        auto a = hits[0], b = hits[1];
        bool boundary = false;
        for (Index e = 0; e < 3; ++e)
            if (!neighbors(i)[e] && t.onEdge(e,a,eps) && t.onEdge(e,b,eps))
                boundary = true;
        if (boundary) continue;
        if (distance(start,b) < distance(start,a)) std::swap(a,b);
        spans.push_back({a,b});
    }
    std::ranges::sort(spans, {}, [start](const Stroke& s) { return distance(start,s.from); });
    return spans;
}

void PhysObject::Tick(float)
{
    if (!body) return;
    const auto pos=Physics::screen(body->position);
    double angle=std::fmod(-body->angle*180/std::numbers::pi,360.);
    if (angle<0) angle+=360.;
    if (pos==pivot_ && angle==rotation_) return;
    checkPoint(pos);
    pivot_=pos;
    setRotation(angle);
}

// A local gesture starts inside one face. Outside entry uses the normal mesh cut.
PhysObject::Plan PhysObject::planCut(Point from, Point to, bool local) const
{
    const double eps = tolerance();
    const auto selected = local ? hitTest(from) : std::nullopt;
    const double length = distance(from, to);
    if (!std::isfinite(length)) throw std::invalid_argument("Non-finite cut");
    if (!selected && length <= eps) return {};

    Plan plan;
    for (Index i = 0; i < size(); ++i)
    {
        const auto& t = triangle(i);
        std::vector<Point> tips;
        if (!selected) tips = t.clip(from, to, eps);
        else if (*selected == i) tips = {from, to};

        // Even a single tip on a shared edge must be inserted in both faces.
        auto children = tips.empty() ? std::vector{t.vertices()} : t.subdivide(tips, eps, selected.has_value());
        if (children.empty()) return {Status::TooSmall, {}, {}};
        const bool cutting = tips.size() == 2 && (!selected || children.size() == 5);
        bool hasCutEdge = false;
        for (const auto& child : children)
        {
            if (children.size()>1 && destructible && Game::config.minTriangleAltitude>0)
            {
                const double twiceArea=2*Triangle::area(child);
                for (Index e=0;e<3;++e)
                    if (twiceArea<Game::config.minTriangleAltitude*
                        distance(child[e].position,child[(e+1)%3].position))
                        return {Status::TooSmall,{},{}};
            }
            Face face{child, children.size() == 1 ? i : noIndex};
            for (Index e = 0; e < 3; ++e)
            {
                const auto a = child[e].position, b = child[(e+1)%3].position;
                if (cutting && edgeKey(a,b) == edgeKey(tips[0],tips[1]))
                {
                    face.seams[e] = Seam::New;
                    hasCutEdge = true;
                }
                for (Index k = 0; k < 3; ++k)
                    if (t.cracked(k) && t.onEdge(k,a,eps) && t.onEdge(k,b,eps))
                        face.seams[e] = Seam::Old;
            }
            plan.faces.push_back(face);
        }
        if (cutting && !hasCutEdge) return {Status::TooSmall, {}, {}};
    }

    plan.links = adjacency(plan.faces);
    if (selected) plan.status = Status::Cut;
    for (Index i = 0; i < plan.faces.size(); ++i)
        for (Index e = 0; e < 3; ++e)
            if (plan.links[i][e] && plan.faces[i].seams[e] == Seam::New)
                plan.status = Status::Cut;
    return plan;
}

std::vector<Triangle::Vertices> PhysObject::fracturePreview(Point from, Point to) const
{
    const auto plan = planCut(from, to, true);
    std::vector<Triangle::Vertices> preview;
    if (plan.status == Status::Cut)
        for (const auto& face : plan.faces)
            if (face.original == noIndex || std::ranges::find(face.seams, Seam::New) != face.seams.end())
                preview.push_back(face.vertices);
    return preview;
}

PhysObject::SplitResult PhysObject::fracture(Point p) { return fracture(p, p); }

PhysObject::SplitResult PhysObject::fracture(Point start, Point end)
{
    return apply(planCut(start, end, true));
}

PhysObject::SplitResult PhysObject::split(Point from, Point to)
{
    return apply(planCut(from, to, false));
}

PhysObject::SplitResult PhysObject::apply(Plan plan)
{
    SplitResult result{plan.status, {}};
    if (plan.status != Status::Cut) return result;

    const auto& faces = plan.faces;
    Graph intact = plan.links;
    for (Index i = 0; i < faces.size(); ++i)
        for (Index e = 0; e < 3; ++e)
            if (faces[i].seams[e] != Seam::Intact) intact[i][e].reset();

    auto groups = components(intact);
    const auto area = [&](const auto& group)
    {
        double sum = 0;
        for (auto i : group) sum += Triangle::area(faces[i].vertices);
        return sum;
    };
    // Reject the complete cut before moving faces. No mass disappears.
    if (body && destructible && groups.size()>1)
    {
        for (const auto& group:groups)
        {
            auto lo=faces[group.front()].vertices[0].position, hi=lo;
            for (auto i:group) for (const auto& vertex:faces[i].vertices)
            {
                const auto p=vertex.position;
                lo.x=std::min(lo.x,p.x); lo.y=std::min(lo.y,p.y);
                hi.x=std::max(hi.x,p.x); hi.y=std::max(hi.y,p.y);
            }
            if (area(group)<Game::config.minFragmentArea ||
                std::min(hi.x-lo.x,hi.y-lo.y)<Game::config.minColliderExtent)
                return {Status::TooSmall,{}};
        }
    }
    std::iter_swap(groups.begin(), std::ranges::max_element(groups, {}, area));

    // Build the new bodies before taking ownership of any existing triangles.
    std::vector<Index> owner(faces.size()), local(faces.size());
    PhysObject retained;
    for (Index g = 0; g < groups.size(); ++g)
    {
        if (g != 0) result.detached.push_back(std::unique_ptr<PhysObject>(new PhysObject()));
        auto& body = g == 0 ? retained : *result.detached.back();
        body.material_ = material_;
        body.rotation_ = rotation_;
        body.localPositions_.reserve(groups[g].size());
        body.graph_.resize(groups[g].size());
        for (Index i : groups[g])
        {
            owner[i] = g;
            local[i] = body.triangles_.size();
            body.triangles_.push_back(faces[i].original == noIndex
                ? std::make_unique<Triangle>(faces[i].vertices, material_.texture) : nullptr);
        }
    }

    for (Index i = 0; i < faces.size(); ++i)
    {
        auto& body = owner[i] == 0 ? retained : *result.detached[owner[i] - 1];
        auto& t = body.triangles_[local[i]];
        if (!t) t = std::move(triangles_[faces[i].original]);
        for (Index e = 0; e < 3; ++e)
        {
            if (const auto j = intact[i][e]) body.graph_[local[i]][e] = local[*j];
            // A separated seam is now an outer boundary, not an internal crack.
            const auto opposite = plan.links[i][e];
            t->cracks_[e] = !intact[i][e] && opposite && owner[*opposite] == owner[i];
        }
    }
    // An explicit pivot stays with the original body. New pieces rotate independently.
    retained.customPivot_ = customPivot_;
    retained.pivot_ = customPivot_ || result.detached.empty() ? pivot_ : retained.centroid();
    retained.cacheLocalPositions();
    for (auto& piece : result.detached)
    {
        piece->pivot_ = piece->centroid();
        piece->cacheLocalPositions();
    }
    retained.body = body;
    retained.destructible = std::move(destructible);
    *this = std::move(retained);
    return result;
}
