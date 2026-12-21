#include "Game.h"
#include "../examples/BallContact.h"
#include "DestructionSystem.h"
#include "Catapulta.h"
#include "PhysObject.h"
#include "PhysObjectsFactory.h"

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
        {
            Spring spring({10,30}, {90,30});
            sf::Texture sample;
            check(sample.create(128,128), "spring frame");
            const auto renderSpring = [&] {
                window.clear(sf::Color::White);
                spring.Draw(window);
                sample.update(window);
                return sample.copyToImage();
            };
            auto image = renderSpring();
            check(image.getPixel(50,30) != sf::Color::White && image.getPixel(95,30) == sf::Color::White,
                  "horizontal spring");
            spring.SetA({60,90});
            spring.SetB({60,10});
            image = renderSpring();
            check(image.getPixel(60,40) != sf::Color::White && image.getPixel(50,30) == sf::Color::White,
                  "vertical spring");
            spring.SetB(spring.GetA());
            check(renderSpring().getPixel(60,40) == sf::Color::White, "coincident endpoints");
        }
        sf::Image grid;
        grid.create(100, 100);
        for (unsigned y = 0; y < 100; ++y)
            for (unsigned x = 0; x < 100; ++x)
                grid.setPixel(x, y, {sf::Uint8(2*x), sf::Uint8(2*y), 130});

        auto texture = std::make_shared<sf::Texture>();
        check(texture->loadFromImage(grid), "upload texture");
        {
            sf::Texture replacement;
            check(replacement.create(50, 200), "button texture");
            ChargeButton button(nullptr);
            button.SetPos({50, 60});
            button.SetScale({0.5f, 0.25f});
            button.SetTexture(*texture);
            const auto checkBounds = [&] {
                check(button.IsInClickBorder({50,60}) && button.IsInClickBorder({99,84}) &&
                      !button.IsInClickBorder({49,60}) && !button.IsInClickBorder({100,84}) &&
                      !button.IsInClickBorder({99,85}), "button position and size");
            };
            checkBounds();
            button.SetTexture(replacement);
            checkBounds();
        }
        {
            Catapulta group;
            auto* button = dynamic_cast<ChargeButton*>(Game::clickable_objects.back());
            check(button != nullptr, "missing group button");
            button->SetTexture(*texture);
            button->SetScale({0.4f, 0.4f});
            button->SetPos({20, 88});
            sf::Texture sample;
            check(sample.create(128, 128), "charge meter frame");
            const auto meter = [&] {
                window.clear(sf::Color::White);
                button->Draw(window);
                sample.update(window);
                return sample.copyToImage();
            };
            const auto empty = meter();
            check(empty.getPixel(19, 20) == sf::Color::White && empty.getPixel(20, 20) != sf::Color::White &&
                  empty.getPixel(59, 20) != sf::Color::White && empty.getPixel(60, 20) == sf::Color::White &&
                  empty.getPixel(40, 79) != sf::Color::White && empty.getPixel(40, 80) == sf::Color::White,
                  "meter size and gap");
            check(!button->IsInClickBorder({40, 20}), "meter outside button hitbox");
            group.StartCharging();
            group.Tick(22.5f / Game::config.CatapultaChargeSpeed);
            const auto half = meter();
            check(half.getPixel(40, 20) == empty.getPixel(40, 20) &&
                  half.getPixel(40, 60) != empty.getPixel(40, 60), "meter fills from bottom");
            group.Tick(22.5f / Game::config.CatapultaChargeSpeed);
            check(meter().getPixel(40, 20) != empty.getPixel(40, 20), "full charge meter");
        }
        {
            Catapulta group;
            auto* button = dynamic_cast<ChargeButton*>(Game::clickable_objects.back());
            check(button != nullptr, "missing group button");
            button->SetTexture(*texture);
            button->SetScale({1,1});
            group.SetPosition({400,300});
            group.SetPosition({400,300});
            check(button->IsInClickBorder({51,226}) && !button->IsInClickBorder({-349,-74}),
                  "button hitbox follows group");
            auto* point = dynamic_cast<BPoint*>(Game::clickable_objects.front());
            check(point && point->GetPosition() == Point(480,262.5f), "point follows group");
            Spring* spring = nullptr;
            for (auto* drawable : Game::drawable_objects)
                if (auto* item = dynamic_cast<Spring*>(drawable)) spring = item;
            check(spring && spring->GetB() == point->GetPosition(), "initial spring endpoint");
            std::vector<const Triangle*> faces;
            for (auto* drawable : Game::drawable_objects)
                if (auto* face = dynamic_cast<const Triangle*>(drawable)) faces.push_back(face);
            check(faces.size() >= 2, "handle faces");
            const auto checkHandleCenter = [&] {
                Point sum{};
                for (auto i = faces.size() - 2; i < faces.size(); ++i)
                    for (const auto& v : faces[i]->vertices()) sum += v.position;
                const auto error = spring->GetA() - sum / 6.f;
                check(std::hypot(error.x, error.y) < 0.001f, "spring at handle center");
            };
            checkHandleCenter();
            const auto a = spring->GetA();
            check(point->Click(point->GetPosition()), "drag spring endpoint");
            point->Release({500,262.5f});
            group.Tick(0.f);
            check(spring->GetA() == a && spring->GetB() == Point(500,262.5f), "dragged endpoint");
            group.StartCharging();
            group.Tick(0.25f);
            check(spring->GetA() != a && spring->GetB() == point->GetPosition(), "animated endpoint");
            checkHandleCenter();
            group.SetPosition({50,25});
            checkHandleCenter();
            check(point->GetPosition() == Point(150,-12.5f) && spring->GetB() == point->GetPosition(), "point moved back");
            check(button->IsInClickBorder({-299,-49}) && !button->IsInClickBorder({51,226}),
                  "button offset after moving back");
        }
        sf::Texture frame;
        check(frame.create(128,128), "allocate frame");
        {
            Material material;
            material.texture = texture;
            auto rect = PhysObjectsFactory::GetRect(40, 80, material);
            rect.setPosition({20,40});
            auto cut = rect.split({20,-5}, {20,85});
            check(cut.detached.size() == 1 && cut.detached[0]->material().texture == texture,
                  "fragment material texture");
            window.clear(sf::Color::White);
            for (auto* drawable : Game::drawable_objects) drawable->Draw(window);
            frame.update(window);
            const auto image = frame.copyToImage();
            // Sample inside texels, away from nearest-neighbor rounding boundaries.
            check(image.getPixel(6,4) == grid.getPixel(16,5) &&
                  image.getPixel(34,4) == grid.getPixel(86,5), "material texture across cut");

            auto ball = PhysObjectsFactory::GetBall(20, material);
            check(ball.triangle(0).texture() == texture &&
                  ball.triangle(0).vertices()[0].texCoords == Point(50,50) &&
                  ball.triangle(0).vertices()[1].texCoords == Point(100,50), "ball texture mapping");
        }
        auto vertices = first;
        for (auto& v : vertices) v.texCoords = v.position;
        PhysObject body({vertices}, texture);
        auto result = body.split({-10,30}, {45,30});
        check(result.status == Status::Cut, "render partial cut");

        window.clear(sf::Color::White);
        for (auto* drawable : Game::drawable_objects) drawable->Draw(window);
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

        for (auto* part : {&body, result.detached[0].get()})
        {
            part->setPivot({0,0});
            part->rotate(90);
            part->setPosition({110,10});
        }
        window.clear(sf::Color::White);
        for (auto* drawable : Game::drawable_objects) drawable->Draw(window);
        frame.update(window);
        const auto rotated = frame.copyToImage();
        check(rotated.getPixel(99,20) == grid.getPixel(10,10) &&
              rotated.getPixel(59,20) == grid.getPixel(10,50), "transformed texture");
        window.close();
    }


    void destructionSystem()
    {
        DestructionSystem scene;
        Material m;
        m.alpha=0;
        auto addWall=[&]() -> PhysObject& {
            auto& object = Game::SpawnPhysObject(std::make_unique<PhysObject>(
                std::vector<Triangle::Vertices>{first,second},Triangle::Texture{},m));
            object.destructible.emplace().baseY = 100.f;
            return object;
        };
        {
            auto directional=m;
            directional.normalResistance=3;
            PhysObject mesh({first,second},{},directional);
            FractureSolver model;
            const FractureSolver::Sample one{{0,50},{1,0},1};
            model.beginContact(mesh,{&one,1},40,42);
            auto ray=model.preview(mesh);
            check(ray && std::abs(ray->to.x-40/(4*(.32+.55*m.strength)))<.001,
                  "normal energy cost");
            directional.alpha=20;
            PhysObject fan({first,second},{},directional);
            model.beginContact(fan,{&one,1},300,42);
            check(std::abs(model.remaining()-300)<.001,"fan energy");
        }
        auto& wall=addWall();
        const FractureSolver::Sample hits[]={
            {{0,75},{1,0},1}, {{0,25},{1,0},1}, {{0,88},{1,0},1}
        };
        check(scene.begin(wall,hits,300,42),"start destruction");
        Game::Tick(0.010f);
        check(scene.count()==0,"destruction advanced too early");
        Game::Tick(0.013f);
        check(scene.count()==1,"automatic destruction tick");
        check(Game::SpawnedObjects().size()==2 && scene.active(),"lost pending cracks");
        check(!scene.anchored(wall) && scene.anchored(*Game::SpawnedObjects()[1]),"large top must be free");
        scene.step();
        scene.step();
        check(Game::SpawnedObjects().size()==4 && !scene.active(),"route cracks to both pieces");
        double total=0;
        int fixed=0;
        for (const auto& part:Game::SpawnedObjects())
        {
            total+=validate(*part);
            if (scene.anchored(*part))
            {
                ++fixed;
                check(part->hitTest({50,95}).has_value(),"wrong base");
            }
        }
        check(fixed==1 && std::abs(total-10000)<0.01,"base or area lost");
        Game::ClearPhysObjects();
        addWall();
        scene.cut({50,-1},{50,101});
        check(Game::SpawnedObjects().size()==2 && scene.anchored(*Game::SpawnedObjects()[0]) &&
              scene.anchored(*Game::SpawnedObjects()[1]),"both halves rest on foundation");
        Game::ClearPhysObjects();
        auto& repeat=addWall();
        repeat.destructible->Hit({0,75},{1,0},300);
        repeat.destructible->Hit({0,88},{1,0},300);
        Game::Tick(.02f);
        Game::Tick(.02f);
        check(Game::SpawnedObjects().size()==3,"second hit follows detached fragment");
        Game::ClearPhysObjects();
    }

    void ballContact()
    {
        PhysObject body({first,second});
        check(!BallContact::sweep(body,{-80,50},{-19,50}),"ball missed");
        check(!BallContact::sweep(body,{-60,-20},{170,-20}),"above wall");
        check(!BallContact::sweep(body,{-60,50},{-60,50}),"zero drag");
        const auto near=BallContact::sweep(body,{-23,50},{-18,50}).value();
        const auto far=BallContact::sweep(body,{-300,50},{150,50}).value();
        check(near.center==far.center && near.samples.size()==3 && far.samples.size()==3,"swept contact");
        check(near.samples[0].position==Point(0,50),"front contact");
        check(BallContact::sweep(body,{-50,3},{30,3}).value().samples.size()==2,"edge clipping");
        check(BallContact::sweep(body,{160,50},{70,50}).value().samples[0].position==Point(100,50),"right edge");
        const auto stamp=BallContact::sweep(body,{50,50},{-50,50}).value();
        check(stamp.center==Point(50,50) && stamp.samples.size()==3,"inside to outside");
        for (const auto& sample : stamp.samples)
        {
            const auto v=sample.position-stamp.center;
            check(std::abs(std::hypot(v.x,v.y)-BallContact::radius)<0.001f,"rim sample radius");
        }
        auto pattern=[&](const BallContact& hit,unsigned seed) {
            PhysObject target({first,second});
            FractureSolver f;
            f.beginContact(target,hit.samples,0,seed);
            check(!f.active(),"zero power");
            f.beginContact(target,hit.samples,180,seed);
            check(std::abs(f.remaining()-180)<0.001f,"shared energy");
            std::vector<Point> path;
            double area=0;
            while (f.active())
            {
                const auto stroke=f.preview(target).value();
                if (path.size()<3) check(stroke.from==hit.samples[path.size()].position,"rim origin");
                path.push_back(stroke.to);
                const float before=f.remaining();
                auto result=f.step(target);
                check(f.remaining()<before,"contact energy decay");
                for (const auto& part:result.detached) area+=validate(*part);
            }
            check(f.count()>=3 && std::abs(area+validate(target)-10000)<0.05,"contact mesh");
            return path;
        };
        const auto reference=pattern(near,42);
        check(reference==pattern(far,42),"air length changed impact");
        check(reference!=pattern(near,43),"different seed same pattern");
    }

    void cornerImpacts()
    {
        const auto saved=Game::config;
        Game::config.minTriangleArea=.1;
        Game::config.minTriangleAltitude=.05;
        Material m;
        m.strength=.95f;
        m.retention=.94f;
        m.alpha=90;
        m.normalResistance=2.5f;
        m.branchLoss=.1f;
        FractureSolver solver;

        // Count actual first cuts (not subsequent branches) from a rotated vertex.
        for (int level=0;level<=4;++level)
        {
            m.hardness=level*.25f;
            auto wall=PhysObjectsFactory::GetRect(100,1000,m);
            wall.setPosition({680,580});
            wall.setRotation(27);
            wall.destructible.emplace();
            const auto corner=wall.triangle(0).vertices()[0].position;
            const auto x=(wall.triangle(0).vertices()[1].position-corner)/100.f;
            const FractureSolver::Sample sample{corner,x+Point(-x.y,x.x),1};
            solver.beginContact(wall,{&sample,1},422.7f,42);
            check(std::abs(solver.remaining()-422.7f)<.001f,"fan conservation");
            for (int i=0;i<3+level;++i)
            {
                const auto ray=solver.preview(wall);
                check(ray && ray->from==corner && wall.hitTest((ray->to+corner)*.5f),
                      "corner ray outside material");
                check(solver.step(wall).status==Status::Cut,"missing initial cut");
            }
            const auto next=solver.preview(wall);
            check(!next || next->from!=corner,"too many initial rays");
        }

        m.hardness=0;
        auto length=[&](float energy) {
            auto wall=PhysObjectsFactory::GetRect(100,1000,m);
            const FractureSolver::Sample sample{{-50,-500},{1,1},1};
            solver.beginContact(wall,{&sample,1},energy,42);
            float total=0;
            while (const auto ray=solver.preview(wall))
            {
                const auto d=ray->to-ray->from;
                if (solver.step(wall).status==Status::Cut) total+=std::hypot(d.x,d.y);
            }
            return total;
        };
        // These energies straddle the former abrupt three-ray threshold.
        const float weak=length(64.293f);
        check(weak>0 && length(67.632f)>=weak,"stronger corner impact lost its main crack");

        auto wall=PhysObjectsFactory::GetRect(100,1000,m);
        const FractureSolver::Sample nearEdge[] = {{{-50.1f,10},{1,0},1}};
        solver.beginContact(wall,nearEdge,150,42);
        check(solver.active() && solver.preview(wall)->from==Point(-50,10),"lost near-edge contact");
        const FractureSolver::Sample away[] = {{{-50.1f,10},{-1,0},1},{{-51,10},{1,0},1}};
        solver.beginContact(wall,away,150,42);
        check(!solver.active(),"false exterior contact");
        const FractureSolver::Sample patch[]={{{-50,0},{1,0},1},{{-55,-502},{1,0},2}};
        solver.beginContact(wall,patch,150,42);
        check(std::abs(solver.remaining()-150)<.001f,"invalid patch consumed energy");
        // A straight cut along an existing boundary cannot change the mesh.
        // Its share must reach the other start without creating extra energy.
        m.alpha=0;
        auto straight=PhysObjectsFactory::GetRect(100,1000,m);
        const FractureSolver::Sample edge[]={{{-50,-500},{1,0},1},{{-50,0},{1,0},1}};
        solver.beginContact(straight,edge,120,42);
        check(solver.step(straight).status==Status::NoChange &&
              std::abs(solver.remaining()-120)<.001f,"lost rejected ray energy");
        check(solver.step(straight).status==Status::Cut,"missing surviving cut");
        Game::config=saved;
    }

    void propagation()
    {
        FractureSolver solver;
        FractureMaterial m;
        m.strength=.55f; // Fixed resistance for the weak crossing below.
        // Isolate straight-line boundary and snapping tests from random bends.
        m.alpha=0;
        {
            PhysObject body({first,second});
            solver.begin(body,{{0,30},{1,0},2},m,42);
            check(!solver.active(), "weak impact");
            solver.begin(body,{{-50,30},{100,0},150},m,42);
            check(solver.preview(body)->from==Point(0,30), "free approach");
            auto result=solver.step(body);
            check(result.detached.size()==1 && !solver.active(), "through impact stop");
            check(std::abs(validate(body)+validate(*result.detached.front())-10000)<0.02,"split area");
        }
        {
            PhysObject body({first,second});
            check(body.split({40,10},{40,70}).status==Status::Cut,"old crack");
            solver.begin(body,{{5,35},{1,0},100},m,42);
            check(solver.preview(body)->to==Point(40,35),"old crack endpoint");
            check(solver.step(body).status==Status::Cut && solver.active(),"cross existing crack");
            check(solver.preview(body)->from==Point(40,35) && solver.preview(body)->to.x>40 &&
                  solver.remaining()>0 && solver.remaining()<100,"one crossing with loss");
            check(solver.step(body).status==Status::Cut && !solver.active(),"continue to outer edge");
            validate(body);
        }
        {
            PhysObject body({first,second});
            check(body.split({40,10},{40,70}).status==Status::Cut,"seed crack");
            solver.begin(body,{{40,25},{0,1},100},m,42);
            check(solver.step(body).status!=Status::Cut && !solver.active(),"no overlapping cut");
            solver.begin(body,{{5,35},{1,0},30},m,42);
            check(solver.step(body).status==Status::Cut && !solver.active(),"weak crossing stops");
            validate(body);
        }
        {
            PhysObject body({first,second});
            const auto saved=Game::config;
            auto& cfg=Game::config;
            check(body.split({40,10},{40,80}).status==Status::Cut,"diagonal target");
            solver.begin(body,{{20,20},{1,1},100},m,42);
            check(solver.step(body).status==Status::Cut && solver.active(),"diagonal crossing");
            const float distance=std::hypot(20.f,20.f);
            const float expected=((100-distance*(.32f+.55f*m.strength))*
                std::pow(m.retention,distance/64)-cfg.crossingEnergyCost)*
                (cfg.crossingMinTransmission+cfg.crossingMaxTransmission)*.5f;
            check(std::abs(solver.remaining()-expected)<.001f,"single angular loss at shared vertex");
            cfg.allowCrackCrossing=false;
            solver.begin(body,{{5,60},{1,0},100},m,42);
            check(solver.step(body).status==Status::Cut && !solver.active(),"crossings disabled");
            Game::config=saved;
        }
        {
            PhysObject body({first,second});
            check(body.split({40,10},{40,80}).status==Status::Cut,"branch target");
            const auto saved=Game::config;
            Game::config.crossingBranchChance=1;
            auto brittle=m;
            brittle.alpha=45;
            brittle.strength=1; // One incident ray, no initial radial fan.
            solver.begin(body,{{35,55},{1,0},300},brittle,42);
            check(solver.step(body).status==Status::Cut && solver.active(),"branch crossing");
            const auto ray=solver.preview(body).value();
            check(ray.to.x>40 && ray.to.y!=ray.from.y && solver.remaining()<300,"forward deflection");
            const float before=solver.remaining();
            (void)solver.step(body);
            check(solver.active() && solver.preview(body)->from==ray.from &&
                  solver.remaining()<before,"second branch shares energy");
            Game::config=saved;
        }
        {
            PhysObject body({first,second});
            FractureMaterial hard=m;
            hard.hardness=1;
            solver.begin(body,{{5,30},{1,0},25},hard,1);
            check(!solver.active(),"hardness threshold");
            solver.begin(body,{{5,30},{1,0},25},m,1);
            const auto base=solver.preview(body)->to.x;
            hard.strength=1;
            hard.hardness=m.hardness;
            solver.begin(body,{{5,30},{1,0},25},hard,1);
            check(solver.preview(body)->to.x<base,"strength effect");
            const auto old=Game::config;
            Game::config.minTriangleArea=5;
            solver.begin(body,{{25,25},{-25,-24.99f},60},m,1);
            check(solver.step(body).status==Status::Cut,"snap near corner");
            check(!solver.active() && std::abs(validate(body)-10000)<0.01,"corner stop");
            Game::config=old;
        }
        m.alpha=48;
        const Triangle::Vertices a{vertex(100,100),vertex(700,100),vertex(700,500)};
        const Triangle::Vertices b{vertex(100,100),vertex(700,500),vertex(100,500)};
        auto replay = [&](const Material& material, unsigned seed)
        {
            PhysObject body({a,b}, {}, material);
            FractureSolver run;
            run.begin(body,{{225,256},{375,0},375},body.material(),seed);
            check(std::abs(run.remaining()-375)<0.001f, "initial energy split");
            std::vector<Point> path;
            double detachedArea=0;
            while (run.active())
            {
                const auto segment=run.preview(body).value();
                const auto again=run.preview(body).value();
                check(again.from==segment.from && again.to==segment.to, "preview drift");
                path.push_back(segment.to);
                const float before=run.remaining();
                auto result=run.step(body);
                check(run.remaining()<before, "replay energy loss");
                for (const auto& part:result.detached) detachedArea+=validate(*part);
                check(path.size()<150, "unbounded replay");
            }
            check(std::abs(detachedArea+validate(body)-240000)<0.5,"replay area");
            check(run.count()>=3,"short replay");
            return path;
        };
        const Material glass{0.84f,0.16f,0.98f,72.f,1.f,{}};
        const Material stone{0.65f,0.88f,0.86f,46.f,8.f,{}};
        const auto path=replay(glass,42);
        check(std::hypot(path.front().x-225.f, path.front().y-256.f)<40.f, "oversized initial segment");
        {
            PhysObject body({a,b}, {}, glass);
            solver.begin(body,{{225,256},{375,0},375},body.material(),42);
            check(solver.step(body).status==Status::Cut,"first radial cut");
            check(solver.preview(body).value().from==Point(225,256),"next ray starts at impact");
            solver.begin(body,{{100,320},{375,0},375},body.material(),42);
            const auto entry=solver.preview(body).value();
            check(solver.step(body).status==Status::Cut,"edge cut");
            check(solver.preview(body).value().from==entry.to,"edge hit follows drag");
        }
        check(path==replay(glass,42),"same seed must replay the same path");
        check(path!=replay(glass,43),"seed must affect growth");
        check(path!=replay(stone,42),"material must affect growth");
        for (unsigned seed=0;seed<32;++seed)
        {
            PhysObject body({a,b});
            solver.begin(body,{{70,280},{300,0},300},m,seed);
            double total=0;
            int iterations=0;
            while (solver.active())
            {
                auto before=solver.remaining();
                auto result=solver.step(body);
                check(solver.remaining()<before,"energy loss");
                if (!result.detached.empty()) check(!solver.active(),"branches after split");
                for (auto& part:result.detached) total+=validate(*part);
                check(++iterations<100,"unbounded tree");
            }
            check(solver.count()>=3,"expected branching");
            check(std::abs(total+validate(body)-240000)<0.5,"tree area");
        }
    }
    void bucketMesh()
    {
        Material material;
        material.strength = 0.75f;
        auto body = PhysObjectsFactory::GetCatapultaAttackPart(material);
        check(body.pivot() == Point{} && body.material().strength == 0.75f, "bucket properties");
        auto smaller = PhysObjectsFactory::GetCatapultaAttackPart(material, 210.f);
        check(smaller.size() == body.size(), "scaled bucket topology");
        float left = smaller.triangle(0).vertices()[0].position.x;
        float right = left;
        for (std::size_t i = 0; i < smaller.size(); ++i)
            for (const auto& vertex : smaller.triangle(i).vertices())
            {
                left = std::min(left, vertex.position.x);
                right = std::max(right, vertex.position.x);
            }
        check(std::abs(right - left - 210.f) < 0.0001f, "total length includes bowl");
        for (std::size_t i = 0; i < body.size(); ++i)
            for (std::size_t j = 0; j < 3; ++j)
            {
                const auto expected = body.triangle(i).vertices()[j].position * 0.5f;
                const auto delta = smaller.triangle(i).vertices()[j].position - expected;
                check(std::hypot(delta.x, delta.y) < 0.0001f, "proportional bucket scaling");
            }
        bool rejected = false;
        try { (void)PhysObjectsFactory::GetCatapultaAttackPart(material, 0.f); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "zero total length");

        Point origin = body.triangle(0).vertices()[0].position;
        double area = 0;
        for (std::size_t i = 0; i < body.size(); ++i)
        {
            area += body.triangle(i).area();
            for (const auto& v : body.triangle(i).vertices())
            {
                origin.x = std::min(origin.x, v.position.x);
                origin.y = std::min(origin.y, v.position.y);
            }
        }
        check(std::abs(area - 16200) < 0.01, "bucket area");
        check(body.hitTest(origin + Point(15,35)) && body.hitTest(origin + Point(125,45)) &&
              body.hitTest(origin + Point(70,75)) && body.hitTest(origin + Point(400,15)), "bucket shape");
        check(!body.hitTest(origin + Point(70,30)) && !body.hitTest(origin + Point(200,45)), "bucket gaps");
        auto cut = body.split(origin + Point(220,-10), origin + Point(220,40));
        check(cut.detached.size() == 1, "connected handle");
    }

    void factory()
    {
        Material material;
        material.strength = 0.8f;
        auto rect = PhysObjectsFactory::GetRect(80.f, 30.f, material);
        auto ball = PhysObjectsFactory::GetBall(20.f, material);
        material.strength = 0.1f;

        check(rect.size() == 2 && rect.triangle(0).area() + rect.triangle(1).area() == 2400,
              "rectangle area");
        for (std::size_t i = 0; i < rect.size(); ++i)
            for (const auto& v : rect.triangle(i).vertices())
            {
                check(std::abs(v.position.x) == 40 && std::abs(v.position.y) == 15, "rectangle bounds");
                check(v.texCoords == v.position + Point(40,15), "rectangle UV");
            }
        auto cut = rect.split({0,-20}, {0,20});
        check(cut.detached.size() == 1, "rectangle split");
        check(rect.material().strength == 0.8f && cut.detached[0]->material().strength == 0.8f,
              "material after split");

        check(ball.material().strength == 0.8f, "ball material");
        check(ball.hitTest({0,0}) && !ball.hitTest({21,0}), "ball bounds");
        for (std::size_t i = 0; i < ball.size(); ++i)
        {
            const auto& links = ball.neighbors(i);
            check(std::count(links.begin(), links.end(), std::nullopt) == 1, "open ball mesh");
            for (const auto& v : ball.triangle(i).vertices())
            {
                const auto p = v.position;
                check(p == Point{} || std::abs(std::hypot(p.x,p.y) - 20.f) < 0.0001f, "ball radius");
                check(v.texCoords == p + Point(20,20), "ball UV");
            }
        }
        check(ball.split({-25,0}, {25,0}).detached.size() == 1, "ball diameter split");

        bool rejected = false;
        try { (void)PhysObjectsFactory::GetBall(0, material); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "zero radius");
        rejected = false;
        try { (void)PhysObjectsFactory::GetRect(10, -5, material); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "negative height");
    }

    void transforms()
    {
        auto rect = PhysObjectsFactory::GetRect(80, 30, {});
        check(rect.pivot() == Point(0,0), "initial pivot");
        rect.setPosition({100,100});
        rect.move({10,20});
        check(rect.pivot() == Point(110,120) && rect.hitTest({145,120}) && !rect.hitTest({0,0}),
              "translated mesh");
        rect.rotate(90);
        check(rect.hitTest({110,155}) && !rect.hitTest({145,120}), "rotated hit test");
        const auto corner = rect.triangle(0).vertices()[0];
        check(corner.position == Point(125,80) && corner.texCoords == Point(0,0), "rotated corner UV");
        rect.setPivot(corner.position);
        check(rect.triangle(0).vertices()[2].position == Point(95,160), "pivot changed geometry");
        rect.setRotation(180);
        check(rect.triangle(0).vertices()[0].position == corner.position &&
              rect.triangle(0).vertices()[2].position == Point(45,50), "rotation around corner");
        check(!rect.clippedStroke({65,40}, {65,90}).empty(), "transformed stroke");
        auto cut = rect.split({65,40}, {65,90});
        check(cut.detached.size() == 1 && rect.pivot() == corner.position, "custom pivot after split");
        auto& piece = *cut.detached[0];
        check(piece.pivot() == Point(55,65) && piece.rotation() == 180, "fragment transform");
        piece.move({200,0});
        piece.rotate(-90);
        check(piece.hitTest({255,65}) && !piece.hitTest({55,65}) && rect.hitTest({90,65}),
              "independent fragment");

        auto ball = PhysObjectsFactory::GetBall(20, {});
        ball.setPosition({320,240});
        const Point start = ball.triangle(0).vertices()[1].position;
        for (int i = 0; i < 3600; ++i) ball.rotate(0.1);
        check(ball.triangle(0).vertices()[1].position == start, "rotation drift");
        ball.setRotation(37);
        check(ball.split({280,240}, {360,240}).detached.size() == 1, "rotated ball split");

        PhysObject body({first, second});
        check(body.pivot() == Point(50,50), "world-space mesh centroid");
        auto result = body.split({25,-10}, {25,110});
        check(result.detached.size() == 1 && body.pivot() == Point(62.5f,50), "retained centroid");
    }

    void dragPoint()
    {
        BPoint point({100,40});
        check(!point.Click({109,49}) && point.Click({104,40}), "circle hit test");
        IClickableObject::DragTo({124,90});
        check(point.GetPosition() == Point(120,40), "horizontal drag offset");
        IClickableObject::DragTo({500,10});
        check(point.GetPosition() == Point(150,40), "right limit");
        check(point.Release({-200,90}), "release outside");
        check(!IClickableObject::DragTo({120,40}) && point.GetPosition() == Point(50,40), "left limit");
        point.Move({100,20});
        check(point.Click({150,60}), "moved hitbox");
        IClickableObject::DragTo({400,80});
        IClickableObject::EndDrag();
        check(point.GetPosition() == Point(250,60), "translated drag limits");
    }

    void groupPosition()
    {
        Catapulta group;
        std::vector<std::pair<const Triangle*, Triangle::Vertices>> original;
        for (auto* drawable : Game::drawable_objects)
            if (auto* triangle = dynamic_cast<const Triangle*>(drawable))
                original.emplace_back(triangle, triangle->vertices());
        check(original.size() >= 4, "missing group triangles");

        for (Point position : {Point{300,200}, Point{300,200}, Point{-25,80}})
        {
            group.SetPosition(position);
            for (const auto& [triangle, vertices] : original)
                for (std::size_t i = 0; i < vertices.size(); ++i)
                {
                    const auto error = triangle->vertices()[i].position - (vertices[i].position + position);
                    check(std::hypot(error.x, error.y) < 0.0001f, "group translation");
                }
        }
    }

    void settings()
    {
        const auto old = Game::config;
        const auto file = "test-geometry.ini";
        std::ofstream(file) << "minTriangleArea=1\nhardness=1\nstrength=0.2\nretention=0.5\nalpha=60\nbranchLoss=4\nseed=21\n";
        check(Game::LoadConfig(file) && Game::config.material.hardness==1 &&
              Game::config.seed==21, "material settings");
        std::ofstream(file) << "minTriangleArea=1\nretention=2\n";
        check(!Game::LoadConfig(file) && Game::config.material.retention==0.5f,"invalid retention");
        std::ofstream(file) << "minTriangleArea = 10\n";
        check(!Game::LoadConfig(file) && Game::config.minTriangleArea==1, "unsafe projectile rejected");
        std::ofstream(file) << "minTriangleArea = 5 # test\nhardness = 0.25\n";
        check(Game::LoadConfig(file) && Game::config.minTriangleArea == 5, "config load");
        check(Game::config.material.hardness == 0.25f, "material config");
        check(Game::config.CatapultaChargeSpeed == 1.f, "default charge speed");
        std::ofstream(file) << "minTriangleArea = 5\nCatapultaChargeSpeed = 0.5\n";
        check(Game::LoadConfig(file) && Game::config.CatapultaChargeSpeed == 0.5f, "charge speed");
        std::ofstream(file) << "minTriangleArea = 5\nCatapultaChargeSpeed = -1\n";
        check(!Game::LoadConfig(file) && Game::config.CatapultaChargeSpeed == 0.5f, "invalid charge speed");
        std::ofstream(file) << "minTriangleArea = -1\n";
        check(!Game::LoadConfig(file) && Game::config.minTriangleArea == 5, "invalid config");
        Game::config.minTriangleArea=50; // isolate the equality boundary in Triangle::valid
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
        cornerImpacts();
        propagation();
        ballContact();
        destructionSystem();
        factory();
        bucketMesh();
        transforms();
        dragPoint();
        groupPosition();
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
