#include "Game.h"
#include "PhysObject.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
    using Status = PhysObject::SplitResult::Status;
    using Point = sf::Vector2f;

    void check(bool valid, const char* message)
    {
        if (!valid) throw std::runtime_error(message);
    }

    sf::Vertex vertex(float x, float y)
    {
        return {{x,y}, sf::Vector2f(2*x + y + 7, 3*y - x + 5)};
    }
    const Triangle::Vertices first{vertex(0,0), vertex(100,0), vertex(0,100)};
    const Triangle::Vertices second{vertex(0,100), vertex(100,100), vertex(100,0)};

    double validate(const PhysObject& body)
    {
        double area = 0;
        for (std::size_t i = 0; i < body.size(); ++i)
        {
            const auto& t = body.triangle(i);
            check(t.area() > 0, "degenerate triangle");
            area += t.area();
            for (std::size_t e = 0; e < 3; ++e)
            {
                const auto& v = t.vertices()[e];
                const auto delta = v.texCoords - vertex(v.position.x, v.position.y).texCoords;
                check(std::hypot(delta.x, delta.y) < 0.001f, "UV seam");
                const auto neighbor = body.neighbors(i)[e];
                if (!neighbor) continue;
                check(!t.cracked(e), "connection across crack");
                const auto& back = body.neighbors(*neighbor);
                check(std::find(back.begin(), back.end(), i) != back.end(), "one-way edge");
            }
        }
        return area;
    }

    void geometry()
    {
        {
            // The stroke stops halfway along the shared diagonal. The wall is still one piece.
            PhysObject body({first, second});
            auto r = body.split({-10,50}, {50,50});
            check(r.status == Status::Cut && r.detached.empty(), "false separation on shared edge");
            check(validate(body) == 10000 && Game::drawable_objects.size() == body.size(),
                  "stale triangles after partial cut");
            auto end = body.split({50,50}, {110,50});
            check(end.detached.size() == 1, "completed diagonal-tip cut");
            check(validate(body) == 5000 && validate(*end.detached.front()) == 5000,
                  "lost area at shared edge");
            check(Game::drawable_objects.size() == body.size() + end.detached.front()->size(),
                  "stale triangles after through cut");
            end.detached.clear();
            check(Game::drawable_objects.size() == body.size(), "deleted piece still registered");
        }
        {
            PhysObject body({first, second});
            auto r = body.split({50,50}, {60,60});
            check(r.status == Status::Cut && r.detached.empty(), "start on a shared edge");
            auto secondCut = body.split({50,50}, {40,40});
            check(secondCut.status == Status::Cut && secondCut.detached.empty(), "two internal tips");
            check(validate(body) == 10000, "internal tips area");
        }
        {
            PhysObject body({first});
            auto r = body.split({15,22}, {53,15});
            check(r.status == Status::Cut && r.detached.empty() && body.size() == 5, "interior cut");
            int cracks = 0;
            for (std::size_t i = 0; i < body.size(); ++i)
                for (std::size_t e = 0; e < 3; ++e)
                    cracks += body.triangle(i).cracked(e);
            check(cracks == 2, "one crack with two sides");
            check(body.split({53,15}, {15,22}).status == Status::NoChange, "duplicate");
            check(validate(body) == 5000, "interior area");
        }
        {
            PhysObject body({first});
            auto r = body.split({-10,23}, {20,23});
            check(r.status == Status::Cut && r.detached.empty() && body.size() == 4, "edge to inside");
            check(validate(body) == 5000, "partial area");
            auto end = body.split({20,23}, {100,23});
            check(end.detached.size() == 1, "completed crack");
            check(validate(body) + validate(*end.detached[0]) == 5000, "continued cut area");
        }
        {
            PhysObject body({first});
            check(body.split({-2,-2}, {-1,-1}).status == Status::NoChange, "line extension");
            check(body.split({-1,1}, {1,-1}).status == Status::NoChange, "touch vertex");
            check(body.split({1,0}, {45,0}).status == Status::NoChange, "boundary overlap");
            check(body.split({15,18}, {15,18}).status == Status::NoChange, "point cut");
            auto r = body.split({-1,33}, {150,33});
            check(r.detached.size() == 1 && body.size() + r.detached[0]->size() == 3, "through cut");
            check(validate(body) + validate(*r.detached[0]) == 5000, "through cut area");
        }
        {
            PhysObject body({first, second});
            auto r = body.split({0,100}, {100,0});
            check(r.detached.size() == 1 && body.size() == 1 && r.detached[0]->size() == 1,
                  "cut on existing edge");
        }
        {
            PhysObject body({first, second});
            auto r = body.split({-20,13}, {120,76});
            check(r.detached.size() == 1, "shared edge intersection");
            check(std::abs(validate(body) + validate(*r.detached[0]) - 10000) < 0.01, "mesh area");
        }
        {
            PhysObject body({first, second});
            auto r = body.split({-5,40}, {74,40});
            check(r.status == Status::Cut && r.detached.empty(), "partial across two faces");
            auto cross = body.split({30,-5}, {30,110});
            check(cross.detached.size() == 2, "intersection preserves old crack");
            double total = validate(body);
            for (const auto& fragment : cross.detached) total += validate(*fragment);
            check(std::abs(total - 10000) < 0.01, "cross area");
        }
    }

    // Optional on machines with an OpenGL context. Read the actual SFML back buffer.
    void render()
    {
        sf::RenderWindow window(sf::VideoMode(128, 128), "Geometry test", sf::Style::None);
        window.setVisible(false);
        sf::Image grid;
        grid.create(100, 100);
        for (unsigned y = 0; y < 100; ++y)
            for (unsigned x = 0; x < 100; ++x)
                grid.setPixel(x, y, {sf::Uint8(2*x), sf::Uint8(2*y), 130});

        auto texture = std::make_shared<sf::Texture>();
        check(texture->loadFromImage(grid), "upload texture");
        auto vertices = first;
        for (auto& v : vertices) v.texCoords = v.position;
        PhysObject body({vertices}, texture);
        auto result = body.split({-10,30}, {45,30});
        check(result.status == Status::Cut, "render partial cut");

        window.clear(sf::Color::White);
        for (auto* drawable : Game::drawable_objects) drawable->Draw(window);
        sf::Texture frame;
        check(frame.create(128,128), "allocate frame");
        frame.update(window);
        const auto pixels = frame.copyToImage();
        bool foundCrack = false;
        for (unsigned y = 28; y <= 31; ++y)
            foundCrack |= pixels.getPixel(15, y) == sf::Color(230,64,34);
        check(foundCrack, "visible partial crack");
        result = body.split({45,30}, {120,30});
        check(result.detached.size() == 1, "render separation");
        window.clear(sf::Color::White);
        for (auto* drawable : Game::drawable_objects) drawable->Draw(window);
        frame.update(window);
        const auto separated = frame.copyToImage();
        for (unsigned y = 2; y < 95; ++y)
            for (unsigned x = 2; x + y < 98; ++x)
                check(separated.getPixel(x, y) == grid.getPixel(x, y), "stale crack, UV or coverage");
        window.close();
    }

    void settings()
    {
        const auto old = Game::config;
        const auto file = "test-geometry.ini";
        std::ofstream(file) << "minTriangleArea = 50 # test\n";
        check(Game::LoadConfig(file) && Game::config.minTriangleArea == 50, "config load");
        std::ofstream(file) << "minTriangleArea = -1\n";
        check(!Game::LoadConfig(file) && Game::config.minTriangleArea == 50, "invalid config");
        bool rejected = false;
        try { Triangle tiny({0,0}, {10,0}, {0,10}); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "area equal to minimum");
        PhysObject body({first});
        check(body.split({0,0}, {1,1}).status == Status::TooSmall, "minimum area");
        check(body.size() == 1 && validate(body) == 5000, "atomic rejection");
        Game::config = old;
    }
}

int main(int argc, char** argv)
{
    try
    {
        geometry();
        {
            const Point start(20,20), end(50,25);
            PhysObject body({first,second});
            check(body.fracture({-10,5},{-1,5}).status==Status::NoChange, "outside start");
            check(body.fracture({50,50},end).status==Status::TooSmall, "edge start");
            check(body.fracturePreview(start,end).size()==5 && body.size()==2,"preview modified mesh");
            const auto result=body.fracture(start,end);
            check(result.detached.empty() && body.size()==6, "two splits in one face");
            auto verify=[&](){
                check(std::abs(validate(body)-10000)<0.01, "area after two point fracture");
                int sides=0;
                for (std::size_t i=0;i<body.size();++i)
                {
                    const auto& t=body.triangle(i);
                    for (std::size_t e=0;e<3;++e)
                    {
                        if (!t.cracked(e)) continue;
                        const auto a=t.vertices()[e].position, b=t.vertices()[(e+1)%3].position;
                        check((a==start && b==end)||(a==end && b==start), "wrong crack");
                        check(!body.neighbors(i)[e], "unbroken link");
                        ++sides;
                    }
                }
                check(sides==2, "both sides of crack");
            };
            verify();
            check(body.fracture({35,15}).status==Status::Cut, "repeat subdivision");
            verify();
        }
        for (Point end : {Point(20,20),Point(80,80),Point(10,10),Point(-10,40)})
        {
            PhysObject body({first,second});
            const auto r=body.fracture({20,20},end);
            check(r.detached.empty() && body.size()==4 && validate(body)==10000, "first split only");
            for (std::size_t i=0;i<body.size();++i)
                for (std::size_t e=0;e<3;++e)
                    check(!body.triangle(i).cracked(e), "false crack");
        }
        {
            PhysObject body({first,second});
            const Point start(-20,25), end(30,25), entry(0,25);
            check(body.fracture({-10,10},{10,-10}).status==Status::NoChange,"touch only");
            check(body.fracture({-10,0},{80,0}).status==Status::NoChange,"along boundary");
            auto spans=body.clippedStroke(start,end);
            check(spans.size()==1 && spans.front().from==entry && spans.front().to==end,"entry point");
            auto preview=body.fracturePreview(start,end);
            auto r=body.fracture(start,end);
            check(r.status==Status::Cut && r.detached.empty(),"outside to inside");
            check(body.size()==preview.size()+1 && validate(body)==10000,"outside preview");
            int sides=0;
            for (std::size_t i=0;i<body.size();++i)
                for (std::size_t e=0;e<3;++e)
                {
                    const auto& t=body.triangle(i);
                    if (!t.cracked(e)) continue;
                    const auto a=t.vertices()[e].position, b=t.vertices()[(e+1)%3].position;
                    check((a==entry && b==end)||(a==end && b==entry),"wrong outside crack");
                    ++sides;
                }
            check(sides==2,"missing crack sides");
        }
        {
            PhysObject body({first,second});
            const Point start(120,35), end(-10,35);
            auto spans=body.clippedStroke(start,end);
            check(spans.size()==2 && spans.front().from==Point(100,35) &&
                  spans.back().to==Point(0,35),"reverse entry across faces");
            auto r=body.fracture(start,end);
            check(r.detached.size()==1 && validate(body)+validate(*r.detached[0])==10000,"through cut");
        }
        settings();
        if (argc == 2 && std::string(argv[1]) == "--render") render();
        check(Game::drawable_objects.empty(), "dangling draw registration");
        std::cout << "Geometry and config tests passed\n";
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
