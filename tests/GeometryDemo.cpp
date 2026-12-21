#include "Game.h"
#include "PhysObject.h"

#include <cmath>
#include <string>

namespace
{
    using Point = sf::Vector2f;

    class GeometryDemo
    {
    public:
        GeometryDemo(sf::RenderWindow& target, Triangle::Texture grid)
            : window(target), texture(std::move(grid)),
              cursor(window.mapPixelToCoords(sf::Mouse::getPosition(window)))
        {
            window.setKeyRepeatEnabled(false);
            restart();
        }

        void restart()
        {
            reset();
            pieces.clear();
            const sf::Vertex a({100, 100}, sf::Vector2f{0, 0});
            const sf::Vertex b({700, 100}, sf::Vector2f{600, 0});
            const sf::Vertex c({700, 500}, sf::Vector2f{600, 400});
            const sf::Vertex d({100, 500}, sf::Vector2f{0, 400});
            std::vector<Triangle::Vertices> mesh{{a,b,c}, {a,c,d}};
            pieces.push_back(std::make_unique<PhysObject>(mesh, texture));
            updateTitle();
        }

        void run()
        {
            while (window.isOpen())
            {
                sf::Event event{};
                while (window.isOpen() && window.pollEvent(event))
                    handle(event);
                if (!window.isOpen()) break;

                window.clear(sf::Color(235, 240, 245));
                drawMesh();
                drawPreview();
                window.display();
            }
        }

    private:
        enum class Tool { Idle, Cut, Triangle, Drag, Fracture };
        sf::RenderWindow& window;
        Triangle::Texture texture;
        Point cursor;
        Tool tool = Tool::Idle;
        std::vector<Point> points;
        std::vector<std::unique_ptr<PhysObject>> pieces;

        void reset(Tool next = Tool::Idle)
        {
            tool = next;
            points.clear();
        }

        void handle(const sf::Event& event)
        {
            switch (event.type)
            {
            case sf::Event::Closed:
                window.close();
                break;
            case sf::Event::KeyPressed:
                keyPressed(event.key);
                break;
            case sf::Event::MouseMoved:
                cursor = window.mapPixelToCoords({event.mouseMove.x, event.mouseMove.y});
                break;
            case sf::Event::GainedFocus:
            case sf::Event::MouseEntered:
                cursor = window.mapPixelToCoords(sf::Mouse::getPosition(window));
                break;
            case sf::Event::LostFocus:
                if (tool == Tool::Drag || tool == Tool::Fracture) reset();
                break;
            case sf::Event::MouseButtonPressed:
                if (event.mouseButton.button == sf::Mouse::Left)
                {
                    reset(Tool::Fracture);
                    cursor = window.mapPixelToCoords({event.mouseButton.x, event.mouseButton.y});
                    points.push_back(cursor);
                }
                else if (event.mouseButton.button == sf::Mouse::Right)
                {
                    reset(Tool::Drag);
                    cursor = window.mapPixelToCoords({event.mouseButton.x, event.mouseButton.y});
                    points.push_back(cursor);
                    updateTitle();
                }
                break;
            case sf::Event::MouseButtonReleased:
                if (tool == Tool::Fracture && event.mouseButton.button == sf::Mouse::Left)
                {
                    cursor = window.mapPixelToCoords({event.mouseButton.x, event.mouseButton.y});
                    const Point origin=points.front();
                    reset();
                    fracture(origin);
                }
                else if (tool == Tool::Drag && event.mouseButton.button == sf::Mouse::Right)
                {
                    cursor = window.mapPixelToCoords({event.mouseButton.x, event.mouseButton.y});
                    cut(points.front(), cursor);
                }
                break;
            default:
                break;
            }
        }

        void keyPressed(const sf::Event::KeyEvent& key)
        {
            if (key.code == sf::Keyboard::Escape)
                window.close();
            else if (key.scancode == sf::Keyboard::Scan::R)
                restart();
            else if (key.code == sf::Keyboard::F5)
                updateTitle(Game::ReloadConfig() ? "Reloaded" : "Config error");
            else if (key.code == sf::Keyboard::BackSpace)
            {
                reset();
                updateTitle();
            }
            else if (key.scancode == sf::Keyboard::Scan::C || key.scancode == sf::Keyboard::Scan::B)
            {
                const Tool selected = key.scancode == sf::Keyboard::Scan::C ? Tool::Cut : Tool::Triangle;
                if (selected != tool) reset(selected);
                if (points.empty())
                {
                    points.push_back(cursor);
                    updateTitle();
                }
                else if (tool == Tool::Cut)
                    cut(points.front(), cursor);
                else
                    addVertex();
            }
        }

        void addVertex()
        {
            if (points.size() == 1)
            {
                if (points.front() == cursor)
                    return updateTitle("Pick another point");
                points.push_back(cursor);
                return updateTitle();
            }

            // Map the checkerboard in world coordinates, also on overlapping triangles.
            const auto vertex = [](Point p) { return sf::Vertex(p, sf::Color(255, 195, 91), p); };
            const Triangle::Vertices face{vertex(points[0]), vertex(points[1]), vertex(cursor)};
            if (!Triangle::valid(face))
                return updateTitle("Too small - retry B");

            pieces.push_back(std::make_unique<PhysObject>(std::vector<Triangle::Vertices>{face}, texture));
            reset();
            updateTitle();
        }

        PhysObject* targetAt(Point p) const
        {
            for (auto it=pieces.rbegin(); it!=pieces.rend(); ++it)
                if ((*it)->hitTest(p)) return it->get();
            return nullptr;
        }

        PhysObject* strokeTarget(Point origin) const
        {
            if (auto* obj=targetAt(origin)) return obj;
            PhysObject* nearest=nullptr;
            float best=0;
            for (auto it=pieces.rbegin(); it!=pieces.rend(); ++it)
            {
                const auto spans=(*it)->clippedStroke(origin,cursor);
                if (spans.empty()) continue;
                const auto delta=spans.front().from-origin;
                const float d=std::hypot(delta.x,delta.y);
                if (!nearest || d<best) { nearest=it->get(); best=d; }
            }
            return nearest;
        }

        void fracture(Point origin)
        {
            auto* obj=strokeTarget(origin);
            if (!obj) return updateTitle("Outside");
            auto result=obj->fracture(origin,cursor);
            if (result.status != PhysObject::SplitResult::Status::Cut)
                return updateTitle("Pick inside a triangle");
            for (auto& part:result.detached) pieces.push_back(std::move(part));
            updateTitle();
        }

        void drawMesh()
        {
            const auto anchor=tool==Tool::Fracture ? points.front() : cursor;
            auto* hovered=(tool==Tool::Idle || tool==Tool::Fracture) ? targetAt(anchor) : nullptr;
            const auto hit=hovered ? hovered->hitTest(anchor) : std::nullopt;
            for (const auto& obj:pieces)
                for (std::size_t i=0;i<obj->size();++i)
                {
                    const auto& t=obj->triangle(i);
                    auto face=t.vertices();
                    const bool selected=obj.get()==hovered && hit==i;
                    if (selected)
                        for (auto& v:face) v.color=sf::Color(255,195,95);
                    window.draw(face.data(),3,sf::Triangles,sf::RenderStates(t.texture().get()));
                    for (std::size_t e=0;e<3;++e)
                    {
                        // Draw a seam without displacing the actual click point.
                        if (pieces.size()>1 && !obj->neighbors(i)[e] && !t.cracked(e))
                            drawSegment(face[e].position,face[(e+1)%3].position,sf::Color(235,240,245));
                        if (t.cracked(e))
                        {
                            drawSegment(face[e].position,face[(e+1)%3].position,sf::Color(240,70,38));
                            continue;
                        }
                        const auto color=
                            selected ? sf::Color(255,168,35) : sf::Color(129,177,187);
                        const sf::Vertex edge[]={{face[e].position,color},{face[(e+1)%3].position,color}};
                        window.draw(edge,2,sf::Lines);
                    }
                }
        }

        void cut(Point from, Point to)
        {
            // Visit each original body once. New fragments join the next cut.
            const auto count = pieces.size();
            std::size_t skipped = 0;
            for (std::size_t i = 0; i < count; ++i)
            {
                auto result = pieces[i]->split(from, to);
                if (result.status == PhysObject::SplitResult::Status::TooSmall)
                    ++skipped;
                for (auto& piece : result.detached)
                    pieces.push_back(std::move(piece));
            }
            reset();
            updateTitle(skipped ? "Too small: " + std::to_string(skipped) : "");
        }

        void drawSegment(Point a, Point b, sf::Color color) const
        {
            const Point delta = b - a;
            const float length = std::hypot(delta.x, delta.y);
            if (length == 0.f) return;

            // Offset both sides equally so the preview stays centered on the cut.
            const Point normal = Point(-delta.y, delta.x) * (1.5f / length);
            const sf::Vertex strip[] = {
                {a - normal, color}, {a + normal, color},
                {b - normal, color}, {b + normal, color}
            };
            window.draw(strip, 4, sf::TriangleStrip);
        }

        void drawPreview() const
        {
            if (points.empty()) return;

            if (tool==Tool::Fracture)
            {
                const auto origin=points.front();
                auto* obj=strokeTarget(origin);
                const auto preview=obj ? obj->fracturePreview(origin,cursor)
                                       : std::vector<Triangle::Vertices>{};
                for (const auto& face : preview)
                    for (std::size_t e=0; e<3; ++e)
                    {
                        const sf::Vertex line[]={{face[e].position,sf::Color::White},
                            {face[(e+1)%3].position,sf::Color::White}};
                        window.draw(line,2,sf::Lines);
                    }
                Point from=origin, to=cursor;
                if (obj && !obj->hitTest(origin) && !preview.empty())
                {
                    const auto spans=obj->clippedStroke(origin,cursor);
                    from=spans.front().from;
                    to=spans.back().to;
                    for (auto span:spans) drawSegment(span.from,span.to,sf::Color(240,70,38));
                }
                else if (preview.size()==5) drawSegment(origin,cursor,sf::Color(240,70,38));
                for (auto point : {from,to})
                {
                    sf::CircleShape mark(4.f);
                    mark.setOrigin(4.f,4.f);
                    mark.setPosition(point);
                    mark.setFillColor(point==from ? sf::Color::White : sf::Color(255,190,30));
                    mark.setOutlineThickness(1.f);
                    mark.setOutlineColor(sf::Color::Black);
                    window.draw(mark);
                }
                return;
            }
            const bool building = tool == Tool::Triangle;
            const sf::Color color = building ? sf::Color(255, 190, 30) : sf::Color(245, 50, 45);
            const sf::Color border(28, 38, 48);
            if (building && points.size() == 2)
            {
                const sf::Color fill(color.r, color.g, color.b, 86);
                const sf::Vertex face[] = {{points[0], fill}, {points[1], fill}, {cursor, fill}};
                window.draw(face, 3, sf::Triangles);
                drawSegment(points[0], points[1], color);
            }
            for (Point p : points)
                drawSegment(p, cursor, color);

            if (building)
            {
                sf::CircleShape marker(5.f);
                marker.setOrigin(5.f, 5.f);
                marker.setFillColor(color);
                marker.setOutlineThickness(2.f);
                marker.setOutlineColor(border);
                for (Point p : points)
                {
                    marker.setPosition(p);
                    window.draw(marker);
                }
            }
            else
            {
                sf::RectangleShape start({12.f, 12.f});
                start.setOrigin(6.f, 6.f);
                start.setPosition(points.front());
                start.setFillColor(color);
                start.setOutlineThickness(2.f);
                start.setOutlineColor(border);
                window.draw(start);
            }

            // The ring follows the pending vertex or the second end of the cut.
            sf::CircleShape tip(7.f);
            tip.setOrigin(7.f, 7.f);
            tip.setPosition(cursor);
            tip.setFillColor(sf::Color::Transparent);
            tip.setOutlineThickness(2.f);
            tip.setOutlineColor(color);
            window.draw(tip);
        }

        void updateTitle(const std::string& message = {}) const
        {
            std::size_t count = 0;
            for (const auto& piece : pieces) count += piece->size();
            std::string hint = "LMB drag crack | RMB cut | R reset | B triangle";
            if (tool == Tool::Cut) hint = "C 1/2 | Backspace cancel";
            if (tool == Tool::Triangle) hint = "B " + std::to_string(points.size()) + "/3 | Backspace cancel";
            window.setTitle(hint + " | Pieces: " + std::to_string(pieces.size()) +
                " | Triangles: " + std::to_string(count) + (message.empty() ? "" : " | " + message));
        }
    };
}

int main()
{
    Game::Initialize();
    sf::Image grid;
    grid.create(600, 400);
    for (unsigned y = 0; y < 400; ++y)
        for (unsigned x = 0; x < 600; ++x)
        {
            const bool dark = ((x / 50 + y / 50) % 2 == 0);
            grid.setPixel(x, y, dark ? sf::Color(36, 82, 105) : sf::Color(67, 144, 153));
        }
    auto texture = std::make_shared<sf::Texture>();
    if (!texture->loadFromImage(grid))
    {
        Game::End();
        return 1;
    }
    texture->setRepeated(true);
    GeometryDemo demo(*Game::window, texture);
    demo.run();
    Game::End();
}
