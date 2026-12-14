#include "Game.h"
#include "FractureSolver.h"
#include "PhysObject.h"

#include <algorithm>
#include <unordered_set>
#include <cmath>
#include <string>

namespace
{
    using Point = sf::Vector2f;

    class SplitDemo
    {
    public:
        explicit SplitDemo(sf::RenderWindow& target)
            : window(target),
              cursor(window.mapPixelToCoords(sf::Mouse::getPosition(window)))
        {
            window.setKeyRepeatEnabled(false);
            restart();
        }

        void restart()
        {
            reset();
            activeBody=nullptr;
            impactIndex=0;
            detached.clear();
            pieces.clear();
            const sf::Vertex a({100, 100}, sf::Vector2f{0, 0});
            const sf::Vertex b({700, 100}, sf::Vector2f{600, 0});
            const sf::Vertex c({700, 500}, sf::Vector2f{600, 400});
            const sf::Vertex d({100, 500}, sf::Vector2f{0, 400});
            std::vector<Triangle::Vertices> mesh{{a,b,c}, {a,c,d}};
            pieces.push_back(std::make_unique<PhysObject>(mesh));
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

                window.clear(sf::Color(32, 36, 40));
                drawMesh();
                drawPreview();
                window.display();
            }
        }

    private:
        enum class Tool { Idle, Cut, Triangle, Drag, Fracture };
        sf::RenderWindow& window;
        std::unordered_set<const PhysObject*> detached;
        Point cursor;
        FractureSolver solver;
        PhysObject* activeBody=nullptr;
        bool wire=false, stepping=false;
        unsigned impactIndex=0;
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
                if (tool==Tool::Fracture) updateTitle();
                break;
            case sf::Event::GainedFocus:
            case sf::Event::MouseEntered:
                cursor = window.mapPixelToCoords(sf::Mouse::getPosition(window));
                break;
            case sf::Event::LostFocus:
                if (tool == Tool::Drag || tool == Tool::Fracture) reset();
                break;
            case sf::Event::MouseButtonPressed:
                if (activeBody) break;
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
            else if (key.scancode == sf::Keyboard::Scan::T)
            {
                wire=!wire;
                updateTitle();
            }
            else if (key.code == sf::Keyboard::Space)
            {
                if (activeBody) advance();
                else { stepping=!stepping; updateTitle(); }
            }
            else if (activeBody)
            {
                if (key.code==sf::Keyboard::BackSpace)
                {
                    activeBody=nullptr;
                    updateTitle("Stopped");
                }
            }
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

            const auto vertex = [](Point p) { return sf::Vertex(p, sf::Color::White, p-Point(100,100)); };
            const Triangle::Vertices face{vertex(points[0]), vertex(points[1]), vertex(cursor)};
            if (!Triangle::valid(face))
                return updateTitle("Too small - retry B");

            pieces.push_back(std::make_unique<PhysObject>(std::vector<Triangle::Vertices>{face}));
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

        void prepare(FractureSolver& simulation, PhysObject& obj, Point origin) const
        {
            const auto d=cursor-origin;
            simulation.begin(obj,{origin,d,std::hypot(d.x,d.y)},Game::config.material,
                             Game::config.seed+impactIndex);
        }

        void fracture(Point origin)
        {
            auto* obj=strokeTarget(origin);
            if (!obj) return updateTitle("Outside");
            prepare(solver,*obj,origin);
            if (!solver.active()) return updateTitle("Below threshold");
            ++impactIndex;
            activeBody=obj;
            advance();
        }

        void advance()
        {
            do
            {
                auto result=solver.step(*activeBody);
                collect(result);
                if (!solver.active()) activeBody=nullptr;
            } while (activeBody && !stepping);
            updateTitle("Cuts "+std::to_string(solver.count())+
                        " | E left "+std::to_string(int(solver.remaining())));
        }

        void collect(PhysObject::SplitResult& result)
        {
            for (auto& piece : result.detached)
            {
                detached.insert(piece.get());
                pieces.push_back(std::move(piece));
            }
        }

        void drawMesh()
        {
            const auto anchor=tool==Tool::Fracture ? points.front() : cursor;
            auto* hovered=wire ? targetAt(anchor) : nullptr;
            const auto hit=hovered ? hovered->hitTest(anchor) : std::nullopt;
            sf::VertexArray fill(sf::Triangles), grid(sf::Lines);
            sf::VertexArray outlines(sf::Triangles), cracks(sf::Triangles);
            auto strip=[](sf::VertexArray& batch,Point a,Point b,Point offset,sf::Color color)
            {
                for (auto p : {a,b,b+offset,a,b+offset,a+offset})
                    batch.append(sf::Vertex(p,color));
            };

            for (const auto& obj:pieces)
            {
                const bool fragment=detached.contains(obj.get());
                for (std::size_t i=0;i<obj->size();++i)
                {
                    const auto& t=obj->triangle(i);
                    const auto& face=t.vertices();
                    const bool selected=hovered==obj.get() && hit==i;
                    const auto shade=selected ? sf::Color(202,202,202) : sf::Color(168,168,168);
                    for (const auto& v:face) fill.append({v.position,shade});
                    for (std::size_t e=0;e<3;++e)
                    {
                        const Point a=face[e].position, b=face[(e+1)%3].position;
                        if (wire)
                        {
                            grid.append({a,sf::Color(114,114,114)});
                            grid.append({b,sf::Color(114,114,114)});
                        }
                        // A separation creates two independent contours. Their vertices
                        // can diverge after another cut, so never pair edges by equality.
                        if (obj->neighbors(i)[e] && !t.cracked(e)) continue;
                        const Point d=b-a;
                        const float length=std::hypot(d.x,d.y);
                        if (length==0) continue;
                        Point n=Point(-d.y,d.x)/length;
                        const Point inside=face[(e+2)%3].position-a;
                        if (inside.x*n.x+inside.y*n.y<0) n=-n;
                        if (fragment && !t.cracked(e))
                            strip(outlines,a,b,n*4.f,sf::Color(255,174,48));
                        strip(cracks,a-n,b-n,n*2.f,sf::Color(26,26,26));
                    }
                }
            }
            window.draw(fill);
            if (wire) window.draw(grid);
            window.draw(outlines);
            window.draw(cracks);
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
                collect(result);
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
            if (activeBody)
            {
                if (auto next=solver.preview(*activeBody))
                    drawSegment(next->from,next->to,sf::Color(255,196,40));
            }
            if (points.empty()) return;

            if (tool==Tool::Fracture)
            {
                const auto origin=points.front();
                auto* obj=strokeTarget(origin);
                Point from=origin, to=cursor;
                drawSegment(origin,cursor,sf::Color(80,130,175,160));
                if (obj)
                {
                    FractureSolver preview;
                    prepare(preview,*obj,origin);
                    if (auto stroke=preview.preview(*obj))
                    {
                        from=stroke->from;
                        to=stroke->to;
                        drawSegment(from,to,sf::Color(245,70,38));
                    }
                }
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
            std::string hint = stepping ? "STEP | Space: next / toggle" : "LMB impact | RMB cut | T mesh | Space step | R reset";
            if (tool==Tool::Fracture && !points.empty())
            {
                const auto d=cursor-points.front();
                hint="Impact E "+std::to_string(int(std::hypot(d.x,d.y)))+
                     " | Red: first cut";
            }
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
    SplitDemo demo(*Game::window);
    demo.run();
    Game::End();
}
