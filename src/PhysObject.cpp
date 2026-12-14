#include "PhysObject.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace
{
    using Point = Triangle::Point;
    using Vertices = Triangle::Vertices;
    using Index = std::size_t;
    using Edge = std::array<float, 4>;
    using Graph = std::vector<PhysObject::Neighbors>;
    constexpr Index noIndex = std::numeric_limits<Index>::max();

    bool less(Point a, Point b)
    {
        return std::tie(a.x, a.y) < std::tie(b.x, b.y);
    }

    Edge edgeKey(Point a, Point b)
    {
        if (less(b, a)) std::swap(a, b);
        return {a.x, a.y, b.x, b.y};
    }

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
        if (less(b, a)) std::swap(a, b);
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

    struct Face
    {
        Vertices vertices;
        std::array<bool, 3> cracked{};
        Index original = noIndex;
        std::array<bool, 3> fresh{};
        std::array<Index, 3> opposite{noIndex, noIndex, noIndex};
    };

    // Collect the endpoints of the finite segment clipped to this convex face.
    // Collinear overlap is handled by the vertex and endpoint checks.
    std::vector<Point> clip(const Vertices& v, Point from, Point to, double eps)
    {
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
        for (Index i = 0; i < 3; ++i)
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

    using Cell = std::array<Point, 3>;

    // Split both adjacent cells when the point lands on an internal edge.
    void insertPoint(std::vector<Cell>& cells, Point p, double eps)
    {
        std::vector<Cell> result;
        for (const auto& cell : cells)
        {
            const double sign = side(cell[0], cell[1], cell[2]) > 0 ? 1 : -1;
            bool inside = true;
            std::array<bool, 3> onEdge{};
            for (Index i = 0; i < 3; ++i)
            {
                const Point a = cell[i], b = cell[(i + 1) % 3];
                const double s = sign * side(a, b, p);
                const double tolerance = eps * distance(a, b);
                inside &= s >= -tolerance;
                onEdge[i] = std::abs(s) <= tolerance;
            }
            if (!inside || std::find(cell.begin(), cell.end(), p) != cell.end())
            {
                result.push_back(cell);
                continue;
            }
            for (Index i = 0; i < 3; ++i)
                if (!onEdge[i]) result.push_back({cell[i], cell[(i + 1) % 3], p});
        }
        cells.swap(result);
    }

    bool subdivide(const Triangle& source, Index index, Point from, Point to,
                   double eps, std::vector<Face>& output)
    {
        const auto& v = source.vertices();
        const Cell original{v[0].position, v[1].position, v[2].position};
        const auto hits = clip(v, from, to, eps);
        if (hits.empty() || (hits.size() == 1 &&
            std::find(original.begin(), original.end(), hits.front()) != original.end()))
        {
            output.push_back({v, {source.cracked(0), source.cracked(1), source.cracked(2)}, index});
            return true;
        }
        if (hits.size() > 2) return false;

        // A segment ending on a shared edge also touches the neighbor at a single
        // point. Insert it on both sides to avoid an unmatched (T-junction) edge.
        const bool cutting = hits.size() == 2;
        std::vector<Cell> cells{original};
        for (auto hit : hits) insertPoint(cells, hit, eps);
        double totalArea = 0;
        bool includesCut = false;
        for (const auto& cell : cells)
        {
            Face face{};
            for (Index i = 0; i < 3; ++i)
            {
                const Point a = cell[i], b = cell[(i + 1) % 3];
                auto it = std::find(original.begin(), original.end(), a);
                face.vertices[i] = it == original.end() ? interpolate(v, a) : v[it - original.begin()];
                face.cracked[i] = cutting && edgeKey(a, b) == edgeKey(hits[0], hits[1]);
                includesCut |= face.cracked[i];
                face.fresh[i] = face.cracked[i];

                // A previous crack can now consist of several shorter edges.
                for (Index j = 0; j < 3; ++j)
                {
                    if (!source.cracked(j)) continue;
                    const Point x = original[j], y = original[(j + 1) % 3];
                    const double tolerance = eps * distance(x, y);
                    if (std::abs(side(x, y, a)) <= tolerance && std::abs(side(x, y, b)) <= tolerance)
                    {
                        face.cracked[i] = true;
                        face.fresh[i] = false;
                    }
                }
            }
            if (cells.size() == 1) face.original = index;
            else if (!Triangle::valid(face.vertices)) return false;
            totalArea += Triangle::area(face.vertices);
            output.push_back(face);
        }
        // A rounded intersection moves a boundary by at most a few float ULPs.
        // On thin faces that error scales with edge length, not triangle area.
        const double perimeter = distance(original[0], original[1]) +
            distance(original[1], original[2]) + distance(original[2], original[0]);
        return (!cutting || includesCut) && std::abs(totalArea - source.area()) <= eps * perimeter;
    }

    Graph buildGraph(std::vector<Face>& faces, bool& changed)
    {
        struct Side { Index face, edge; };
        std::map<Edge, Side> edges;
        Graph graph(faces.size());
        for (Index i = 0; i < faces.size(); ++i)
        {
            auto& current = faces[i];
            for (Index e = 0; e < 3; ++e)
            {
                const auto key = edgeKey(current.vertices[e].position, current.vertices[(e+1)%3].position);
                auto [it, first] = edges.emplace(key, Side{i, e});
                if (first) continue;
                const auto [j, f] = it->second;
                if (j == noIndex)
                    throw std::invalid_argument("More than two triangles share an edge");
                it->second.face = noIndex;
                if (current.cracked[e] || faces[j].cracked[f])
                {
                    changed |= current.fresh[e] || faces[j].fresh[f];
                    current.cracked[e] = faces[j].cracked[f] = true;
                    current.opposite[e] = j;
                    faces[j].opposite[f] = i;
                }
                else
                {
                    graph[i][e] = j;
                    graph[j][f] = i;
                }
            }
        }
        // A cut along the outer contour does not break a connection.
        for (const auto& entry : edges)
        {
            const auto [i, e] = entry.second;
            if (i != noIndex && faces[i].fresh[e]) faces[i].cracked[e] = false;
        }
        return graph;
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

PhysObject::PhysObject(const std::vector<Vertices>& mesh, Triangle::Texture texture)
{
    if (mesh.empty()) throw std::invalid_argument("Empty mesh");
    std::vector<Face> faces;
    for (const auto& v : mesh)
    {
        triangles_.push_back(std::make_unique<Triangle>(v, texture));
        faces.push_back({v});
    }
    bool changed = false;
    graph_ = buildGraph(faces, changed);
    if (components(graph_).size() != 1)
        throw std::invalid_argument("Initial mesh must be connected by shared edges");
}

std::optional<std::size_t> PhysObject::hitTest(Point p) const
{
    if (!std::isfinite(p.x) || !std::isfinite(p.y)) return {};
    for (Index i = 0; i < size(); ++i)
    {
        const auto& v = triangle(i).vertices();
        const auto a = v[0].position, b = v[1].position, c = v[2].position;
        const double x = side(a,b,p), y = side(b,c,p), z = side(c,a,p);
        if (std::min({x,y,z}) >= 0 || std::max({x,y,z}) <= 0) return i;
    }
    return {};
}

namespace
{
    // Strict interior only: a tip on an edge cannot produce three valid faces.
    bool divide(const Vertices& face, Point p, std::array<Vertices,3>& children)
    {
        const auto tip = interpolate(face,p);
        const double winding = side(face[0].position,face[1].position,face[2].position);
        for (Index e=0; e<3; ++e)
        {
            const auto& a=face[e];
            const auto& b=face[(e+1)%3];
            if (side(a.position,b.position,p)*winding <= 0) return false;
            children[e]={tip,a,b};
            if (!Triangle::valid(children[e])) return false;
        }
        return true;
    }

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
    if (!std::isfinite(distance(start,end)) || distance(start,end)<=eps) return spans;
    for (Index i=0; i<size(); ++i)
    {
        const auto& v = triangle(i).vertices();
        const auto hits = clip(v,start,end,eps);
        if (hits.size()!=2) continue;
        auto a=hits[0], b=hits[1];
        bool boundary=false;
        for (Index e=0; e<3; ++e)
        {
            if (neighbors(i)[e]) continue;
            const auto x=v[e].position, y=v[(e+1)%3].position;
            const double limit=eps*distance(x,y);
            if (std::abs(side(x,y,a))<=limit && std::abs(side(x,y,b))<=limit)
                boundary=true;
        }
        if (boundary) continue;
        if (distance(start,b)<distance(start,a)) std::swap(a,b);
        spans.push_back({a,b});
    }
    std::sort(spans.begin(),spans.end(),[&](const Stroke& a,const Stroke& b){
        return distance(start,a.from)<distance(start,b.from);
    });
    return spans;
}

std::vector<Triangle::Vertices> PhysObject::fracturePreview(Point start, Point end) const
{
    const auto hit = hitTest(start);
    std::array<Vertices,3> first;
    if (!hit)
    {
        if (clippedStroke(start,end).empty()) return {};
        const double eps=tolerance();
        std::vector<Face> faces;
        for (Index i=0; i<size(); ++i)
            if (!subdivide(triangle(i),i,start,end,eps,faces)) return {};
        std::vector<Vertices> preview;
        for (const auto& face : faces)
            if (face.original==noIndex || face.fresh[0] || face.fresh[1] || face.fresh[2])
                preview.push_back(face.vertices);
        return preview;
    }
    if (!divide(triangle(*hit).vertices(), start, first)) return {};

    std::vector<Vertices> result(first.begin(), first.end());
    if (start == end || !std::isfinite(end.x) || !std::isfinite(end.y)) return result;
    for (Index i = 0; i < first.size(); ++i)
    {
        std::array<Vertices,3> second;
        if (!divide(first[i], end, second)) continue;
        result[i] = second[0];
        result.push_back(second[1]);
        result.push_back(second[2]);
        break;
    }
    return result;
}

PhysObject::SplitResult PhysObject::fracture(Point p)
{
    return fracture(p,p);
}

PhysObject::SplitResult PhysObject::fracture(Point start, Point end)
{
    using Status = SplitResult::Status;
    const auto hit = hitTest(start);
    if (!hit)
    {
        if (clippedStroke(start,end).empty()) return {};
        // split clips each face from the original line, avoiding rounding at shared edges.
        return split(start,end);
    }
    const auto replacement = fracturePreview(start,end);
    if (replacement.empty()) return {Status::TooSmall,{}};

    // Both tips are internal. The faces still connect around either tip.
    // Preserve old cracks on the original boundary and all unaffected faces.
    std::vector<Face> faces;
    faces.reserve(size()-1+replacement.size());
    const auto& old = triangle(*hit);
    const auto& v = old.vertices();
    for (Index i = 0; i < size(); ++i)
    {
        if (i != *hit)
        {
            faces.push_back({triangle(i).vertices(),triangle(i).cracks_,i});
            continue;
        }
        for (const auto& child : replacement)
        {
            Face face{child};
            for (Index e = 0; e < 3; ++e)
            {
                const auto key = edgeKey(child[e].position,child[(e+1)%3].position);
                face.cracked[e] = replacement.size()==5 && key==edgeKey(start,end);
                for (Index k = 0; k < 3; ++k)
                    if (old.cracked(k) && key==edgeKey(v[k].position,v[(k+1)%3].position))
                        face.cracked[e] = true;
            }
            faces.push_back(face);
        }
    }

    bool changed = false;
    auto links = buildGraph(faces,changed);
    std::vector<std::unique_ptr<Triangle>> next(faces.size());
    for (Index i = 0; i < faces.size(); ++i)
        if (faces[i].original == noIndex)
            next[i] = std::make_unique<Triangle>(faces[i].vertices,old.texture());
    for (Index i = 0; i < faces.size(); ++i)
    {
        if (faces[i].original != noIndex)
            next[i] = std::move(triangles_[faces[i].original]);
        next[i]->cracks_ = faces[i].cracked;
    }
    triangles_ = std::move(next);
    graph_ = std::move(links);
    return {Status::Cut,{}};
}

PhysObject::SplitResult PhysObject::split(Point from, Point to)
{
    using Status = SplitResult::Status;
    if (!std::isfinite(from.x) || !std::isfinite(from.y) ||
        !std::isfinite(to.x) || !std::isfinite(to.y))
        throw std::invalid_argument("Non-finite cut");
    if (from == to) return {};

    const double eps = tolerance();
    if (distance(from, to) <= eps) return {};

    // Build the proposed mesh before touching the live objects or their draw registrations.
    std::vector<Face> faces;
    for (Index i = 0; i < size(); ++i)
        if (!subdivide(triangle(i), i, from, to, eps, faces))
            return {Status::TooSmall, {}};

    bool changed = false;
    const auto graph = buildGraph(faces, changed);
    if (!changed) return {};
    auto groups = components(graph);
    auto groupArea = [&](const auto& group)
    {
        double sum = 0;
        for (Index i : group) sum += Triangle::area(faces[i].vertices);
        return sum;
    };
    auto largest = std::max_element(groups.begin(), groups.end(), [&](const auto& a, const auto& b)
    {
        return groupArea(a) < groupArea(b);
    });
    std::iter_swap(groups.begin(), largest);

    // Only unfinished cracks have two sides inside the same rigid body.
    // Once the sides separate, they are ordinary outer edges of their pieces.
    std::vector<Index> owner(faces.size());
    for (Index g = 0; g < groups.size(); ++g)
        for (Index i : groups[g]) owner[i] = g;
    for (Index i = 0; i < faces.size(); ++i)
    {
        for (Index e = 0; e < 3; ++e)
        {
            const Index other = faces[i].opposite[e];
            faces[i].cracked[e] = other != noIndex && owner[i] == owner[other];
        }
    }

    // Allocate first, then transfer unchanged triangles without reapplying a reloaded threshold.
    std::vector<std::unique_ptr<Triangle>> created(faces.size());
    const auto texture = triangle(0).texture();
    for (Index i = 0; i < faces.size(); ++i)
        if (faces[i].original == noIndex)
            created[i] = std::make_unique<Triangle>(faces[i].vertices, texture);

    SplitResult result{Status::Cut, {}};
    result.detached.reserve(groups.size() - 1);
    PhysObject retained;
    std::vector<Index> local(faces.size());
    for (Index g = 0; g < groups.size(); ++g)
    {
        const auto& group = groups[g];
        if (g != 0) result.detached.push_back(std::unique_ptr<PhysObject>(new PhysObject()));
        auto& object = g == 0 ? retained : *result.detached.back();
        object.triangles_.resize(group.size());
        object.graph_.resize(group.size());
        for (Index k = 0; k < group.size(); ++k) local[group[k]] = k;
        for (Index i : group)
        {
            auto links = graph[i];
            for (auto& link : links)
                if (link) link = local[*link];
            object.graph_[local[i]] = links;
        }
    }

    for (Index g = 0; g < groups.size(); ++g)
    {
        auto& object = g == 0 ? retained : *result.detached[g - 1];
        for (Index i : groups[g])
        {
            const Index original = faces[i].original;
            auto& ptr = object.triangles_[local[i]];
            ptr = original == noIndex ? std::move(created[i]) : std::move(triangles_[original]);
            ptr->cracks_ = faces[i].cracked;
        }
    }
    *this = std::move(retained);
    return result;
}
