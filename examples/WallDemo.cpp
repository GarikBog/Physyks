#include "Game.h"
#include "BallContact.h"
#include "DestructionSystem.h"
#include "PhysObject.h"
#include "SideScene.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

namespace
{
    using Point = sf::Vector2f;

    // Visual presets, not measured properties. Order matches the number keys.
    struct Preset { const char* name; sf::Color shade; Material material; };
    const Preset presets[] = {
        {"Config",   {176,176,173}, {}},
        {"Concrete", {194,186,172}, {.hardness=.24f, .strength=.48f, .retention=.93f, .alpha=82.f, .branchLoss=3.f}},
        {"Glass",    {176,209,221}, {.hardness=.84f, .strength=.16f, .retention=.98f, .alpha=72.f, .branchLoss=1.f}},
        {"Stone",    {161,169,178}, {.hardness=.65f, .strength=.88f, .retention=.86f, .alpha=46.f, .branchLoss=8.f}}
    };

    class WallDemo
    {
    public:
        explicit WallDemo(sf::RenderWindow& target)
            : window(target),
              cursor(window.mapPixelToCoords(sf::Mouse::getPosition(window)))
        {
            window.setKeyRepeatEnabled(false);
            for (const char* path : {"C:/Windows/Fonts/segoeui.ttf",
                                     "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                                     "/System/Library/Fonts/Supplemental/Arial.ttf"})
                if (std::filesystem::exists(path) && font.loadFromFile(path))
                {
                    showLabels=true;
                    break;
                }
            restart();
        }

        void restart()
        {
            reset();
            destruction.cancel();
            Game::ClearPhysObjects();
            contact.reset();
            const float x=sideView ? SideScene::left : 100.f;
            const float y=sideView ? SideScene::top : 100.f;
            const float right=sideView ? SideScene::right : 700.f;
            const float bottom=sideView ? SideScene::ground : 500.f;
            const sf::Vertex a({x,y}, Point{0,0});
            const sf::Vertex b({right,y}, Point{right-x,0});
            const sf::Vertex c({right,bottom}, Point{right-x,bottom-y});
            const sf::Vertex d({x,bottom}, Point{0,bottom-y});
            if (sideView) scene.finishWall(preset==2);
            std::vector<Triangle::Vertices> mesh{{a,b,c}, {a,c,d}};
            Game::SpawnPhysObject(std::make_unique<PhysObject>(mesh, Triangle::Texture{}, material())).destructible.emplace().baseY = bottom;
            updateTitle();
        }

        void run()
        {
            sf::Clock clock;
            while (window.isOpen())
            {
                const float dt=clock.restart().asSeconds();
                sf::Event event{};
                while (window.isOpen() && window.pollEvent(event))
                    handle(event);
                if (!window.isOpen()) break;
                if (!stepping && destruction.update(dt)) showProgress();

                window.clear(sf::Color(23, 28, 35));
                if (sideView) scene.drawBackdrop(window);
                drawMesh();
                drawPreview();
                if (showLabels) drawPanel();
                window.display();
            }
        }

    private:
        enum class Tool { Idle, Cut, Triangle, Drag, Fracture };
        sf::RenderWindow& window;
        SideScene scene;
        bool sideView=true;
        sf::Font font;
        bool showLabels=false;
        DestructionSystem destruction;
        Point cursor;
        bool wire=false, stepping=false;
        int preset = 0;
        int power=35;
        float wheelRemainder=0.f;
        struct Gesture { Point from, to; unsigned seed; int power; };
        std::optional<Gesture> last;
        std::optional<BallContact> contact;
        sf::Clock flash;
        Material material() const
        {
            return preset == 0 ? Game::config.material : presets[preset].material;
        }
        unsigned impactIndex=0;
        Tool tool = Tool::Idle;
        std::vector<Point> points;
        const std::vector<std::unique_ptr<PhysObject>>& pieces=Game::SpawnedObjects();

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
            case sf::Event::MouseWheelScrolled:
                if (event.mouseWheelScroll.wheel==sf::Mouse::VerticalWheel)
                {
                    wheelRemainder+=event.mouseWheelScroll.delta;
                    const int steps=int(wheelRemainder);
                    wheelRemainder-=steps;
                    power=std::clamp(power+5*steps,0,100);
                    updateTitle();
                }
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
                cursor = window.mapPixelToCoords({event.mouseButton.x, event.mouseButton.y});
                if (showLabels && event.mouseButton.button == sf::Mouse::Left &&
                    cursor.y >= 20 && cursor.y <= 52)
                {
                    for (int i=0; i<4; ++i)
                    {
                        const float x=100.f+154.f*i;
                        if (cursor.x < x || cursor.x > x+138) continue;
                        preset=i;
                        restart();
                        return;
                    }
                }
                if (destruction.active()) break;
                if (event.mouseButton.button == sf::Mouse::Left)
                {
                    reset(Tool::Fracture);
                    points.push_back(cursor);
                }
                else if (event.mouseButton.button == sf::Mouse::Right)
                {
                    reset(Tool::Drag);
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
                    fracture({origin, cursor, Game::config.seed + impactIndex++,power});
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
            else if (key.scancode == sf::Keyboard::Scan::V)
            {
                sideView=!sideView;
                last.reset();
                restart();
            }
            else if (key.scancode == sf::Keyboard::Scan::R)
            {
                ++impactIndex;
                restart();
            }
            else if (key.code >= sf::Keyboard::Num0 && key.code <= sf::Keyboard::Num3)
            {
                preset = key.code - sf::Keyboard::Num0;
                restart();
            }
            else if (key.code == sf::Keyboard::Enter && last)
            {
                restart();
                power=last->power;
                fracture(*last);
            }
            else if (key.scancode == sf::Keyboard::Scan::T)
            {
                wire=!wire;
                updateTitle();
            }
            else if (key.code == sf::Keyboard::Space)
            {
                if (destruction.active() && stepping) advance();
                else { stepping=!stepping; updateTitle(); }
            }
            else if (destruction.active())
            {
                if (key.code==sf::Keyboard::BackSpace)
                {
                    destruction.cancel();
                    updateTitle("Stopped");
                }
            }
            else if (key.code == sf::Keyboard::F5)
            {
                if (!Game::ReloadConfig()) return updateTitle("Config error");
                preset = 0;
                restart();
            }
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

            Game::SpawnPhysObject(std::make_unique<PhysObject>(std::vector<Triangle::Vertices>{face},
                                                         Triangle::Texture{}, material())).destructible.emplace();
            reset();
            updateTitle();
        }

        PhysObject* targetAt(Point p) const
        {
            for (auto it=pieces.rbegin(); it!=pieces.rend(); ++it)
                if ((*it)->hitTest(p)) return it->get();
            return nullptr;
        }

        struct Target { PhysObject* body; BallContact hit; };
        std::optional<Target> aim(Point origin, Point end) const
        {
            std::optional<Target> nearest;
            for (auto it=pieces.rbegin(); it!=pieces.rend(); ++it)
            {
                auto hit=BallContact::sweep(**it,origin,end);
                if (hit && (!nearest || hit->travel<nearest->hit.travel))
                    nearest=Target{it->get(),std::move(*hit)};
            }
            return nearest;
        }

        void fracture(Gesture gesture)
        {
            auto target=aim(gesture.from,gesture.to);
            if (!target) return updateTitle("Outside");
            last=gesture;
            contact=std::move(target->hit);
            flash.restart();
            if (!destruction.begin(*target->body,contact->samples,6.f*gesture.power,gesture.seed))
                return updateTitle("Below threshold");
            advance();
        }

        void advance()
        {
            destruction.step();
            showProgress();
        }

        void showProgress()
        {
            updateTitle("Cuts "+std::to_string(destruction.count())+
                        " | E left "+std::to_string(int(destruction.remaining())));
        }

        void drawPanel() const
        {
            const sf::Color ink(234,239,244), muted(169,182,196), accent(255,195,101);
            auto label=[&](float x, float y, const std::string& text, sf::Color color, unsigned size=15)
            {
                sf::Text line(text,font,size);
                line.setFillColor(color);
                line.setPosition(x,y);
                window.draw(line);
            };
            for (int i=0; i<4; ++i)
            {
                const float x=100.f+154.f*i;
                const bool selected=i==preset;
                sf::RectangleShape tab({138,32});
                tab.setPosition(x,20);
                tab.setFillColor(selected ? presets[i].shade : sf::Color(40,48,58));
                window.draw(tab);
                label(x+12,25,std::to_string(i)+"    "+presets[i].name,
                      selected ? sf::Color(17,22,30) : ink);
            }
            const auto mat=material();
            auto percent=[](float value){return std::to_string(std::lround(100*value))+"%";};
            label(100,65,"Hardness  "+percent(mat.hardness),muted);
            label(260,65,"Strength  "+percent(mat.strength),muted);
            label(420,65,"Pieces  "+std::to_string(pieces.size()),ink);
            label(580,65,"Cuts  "+std::to_string(destruction.count()),accent);
            label(100,510,"Power   "+std::to_string(power)+"%",accent);
            for (int i=0;i<20;++i)
            {
                sf::RectangleShape bar({10,12});
                bar.setPosition(208.f+13*i,515);
                bar.setFillColor(i*5<power ? accent : sf::Color(64,75,88));
                window.draw(bar);
            }
            label(488,510,"Mouse wheel    /    5% per step",muted);
            label(100,537,"LMB   Aim & release      RMB   Cut      Enter   Replay      R   Reset      T   Mesh",ink);
            label(100,565,stepping ? "STEP    Space   Next" : "AUTO    Space   Step",accent);
            label(306,565,sideView ? "V   Front view" : "V   Side view",ink);
            label(460,565,"Backspace   Cancel     F5   Config",muted);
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
                const bool fragment=!destruction.anchored(*obj);
                for (std::size_t i=0;i<obj->size();++i)
                {
                    const auto& t=obj->triangle(i);
                    const auto& face=t.vertices();
                    const bool selected=hovered==obj.get() && hit==i;
                    const auto shade=selected ? sf::Color(230,230,227) : presets[preset].shade;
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
                        if (t.cracked(e))
                            strip(cracks,a+n,b+n,n*0.85f,sf::Color(255,255,255,88));
                        strip(cracks,a-n,b-n,n*2.f,sf::Color(26,26,26));
                    }
                }
            }
            window.draw(fill);
            if (sideView && !wire) scene.drawSurface(window);
            if (wire) window.draw(grid);
            window.draw(outlines);
            window.draw(cracks);
        }

        void cut(Point from, Point to)
        {
            const auto skipped=destruction.cut(from,to);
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

        void drawBall(Point center, const BallContact* hit) const
        {
            const float r=BallContact::radius;
            sf::CircleShape ball(r,48);
            ball.setOrigin(r,r);
            ball.setPosition(center);
            ball.setFillColor({40,54,71,225});
            ball.setOutlineThickness(1.5f);
            ball.setOutlineColor(hit ? sf::Color(255,193,81) : sf::Color(231,241,247));
            window.draw(ball);
            sf::CircleShape shine(5);
            shine.setPosition(center-Point(11,12));
            shine.setFillColor({209,230,249,156});
            window.draw(shine);
            if (!hit) return;
            for (const auto& sample : hit->samples)
            {
                const float size=sample.weight>1 ? 4.f : 3.f;
                sf::CircleShape mark(size);
                mark.setOrigin(size,size);
                mark.setPosition(sample.position);
                mark.setFillColor({255,192,67});
                mark.setOutlineThickness(1);
                mark.setOutlineColor({38,35,28});
                window.draw(mark);
            }
        }

        void drawPreview() const
        {
            if (destruction.active() && stepping)
            {
                if (auto next=destruction.preview())
                    drawSegment(next->from,next->to,sf::Color(255,196,40));
            }
            if (points.empty())
            {
                if (contact && flash.getElapsedTime().asMilliseconds()<600)
                    drawBall(contact->center,&*contact);
                return;
            }

            if (tool==Tool::Fracture)
            {
                const auto origin=points.front();
                const auto target=aim(origin,cursor);
                const auto center=target ? target->hit.center : cursor;
                drawSegment(origin,center,sf::Color(38,63,80,200));
                drawBall(center,target ? &target->hit : nullptr);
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
            std::string hint = stepping ? "STEP | Space: next" : "0-3 material | Enter replay | T mesh | R reset";
            if (tool==Tool::Fracture && !points.empty())
            {
                hint="Wheel: power | Gold: contact";
            }
            if (tool == Tool::Cut) hint = "C 1/2 | Backspace cancel";
            if (tool == Tool::Triangle) hint = "B " + std::to_string(points.size()) + "/3 | Backspace cancel";
            window.setTitle(std::string(sideView ? "Side [V] | " : "Front [V] | ") + presets[preset].name + " | " +
                "Power "+std::to_string(power)+"% | "+(message.empty() ? hint : message) + " | Pieces: " + std::to_string(pieces.size()) +
                " | Triangles: " + std::to_string(count));
        }
    };
}

int main()
{
    Game::Initialize();
    WallDemo demo(*Game::window);
    demo.run();
    Game::End();
}
