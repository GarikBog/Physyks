#include "Game.h"
#include "PhysObjectsFactory.h"

#include <SFML/System/Clock.hpp>
#include <algorithm>
#include <fstream>
#include <optional>

#include "Catapulta.h"
#include "DestructionSystem.h"
#include "SceneView.h"

namespace Game
{
    std::unique_ptr<sf::RenderWindow> window;
    std::vector<IClickableObject*> clickable_objects;
    std::vector<IDrawableObject*> drawable_objects;

    void RegisterClickableObject(IClickableObject* obj) { clickable_objects.push_back(obj); }
    void RegisterDrawableObject(IDrawableObject* obj) { drawable_objects.push_back(obj); }
    void UnregisterClickableObject(IClickableObject* obj) { std::erase(clickable_objects, obj); }
    void UnregisterDrawableObject(IDrawableObject* obj) { std::erase(drawable_objects, obj); }

    Physics::World physics;
    double projectileRadius = .25, projectileDensity = 2000;
    static bool diagnostics = false;
    static unsigned nextId = 1;

    static std::vector<PhysObject*> meshes;
    static std::vector<ITickableObject*> ticks;
    static PhysObject* projectile = nullptr;

    static std::vector<std::unique_ptr<PhysObject>> owned;

    const std::vector<std::unique_ptr<PhysObject>>& SpawnedObjects() { return owned; }

    PhysObject& SpawnPhysObject(std::unique_ptr<PhysObject> mesh)
    {
        if (!mesh) throw std::invalid_argument("Missing mesh");
        return *owned.emplace_back(std::move(mesh));
    }

    PhysObject& SpawnPhysObject(PhysObject&& mesh)
    {
        return SpawnPhysObject(std::make_unique<PhysObject>(std::move(mesh)));
    }

    bool DestroyPhysObject(PhysObject& mesh)
    {
        if (projectile == &mesh) projectile = nullptr;
        return std::erase_if(owned, [&](const auto& p){ return p.get() == &mesh; }) != 0;
    }

    void ClearPhysObjects()
    {
        projectile = nullptr;
        owned.clear();
    }

    void SpawnProjectile(sf::Vector2f position, sf::Vector2f velocity)
    {
        auto body = Physics::Body::sphere(Physics::Vec(position),projectileRadius,projectileDensity);
        body.velocity = Physics::Vec(velocity);
        body.id = nextId++;
        auto shot = std::make_unique<PhysObject>(PhysObjectsFactory::GetBall(
            float(projectileRadius*Physics::scale),config.material));
        shot->body = body;
        shot->Tick(0);
        if (projectile) DestroyPhysObject(*projectile);
        projectile = &SpawnPhysObject(std::move(shot));
    }

    static std::vector<ITickableObject*>& tickableObjects()
    {
        return ticks;
    }

    void RegisterTickableObject(ITickableObject* obj)
    {
        tickableObjects().push_back(obj);
    }

    void UnregisterTickableObject(ITickableObject* obj)
    {
        // Keep indices stable if a callback destroys an object during the tick.
        auto& objects = tickableObjects();
        const auto it = std::find(objects.begin(), objects.end(), obj);
        if (it != objects.end()) *it = nullptr;
    }

    const std::vector<PhysObject*>& GetPhysObjects() { return meshes; }
    void RegisterPhysObject(PhysObject* mesh) { meshes.push_back(mesh); }
    void UnregisterPhysObject(PhysObject* mesh) { std::erase(meshes, mesh); }

    static std::vector<Physics::Body*> bodies()
    {
        std::vector<Physics::Body*> result;
        for (auto* mesh : meshes)
            if (mesh->body)
            {
                if (!mesh->body->id) mesh->body->id = nextId++;
                result.push_back(&*mesh->body);
            }
        return result;
    }

    void Tick(float TimeDelta)
    {
        auto& objects = tickableObjects();
        const auto start = SimulationStats::Clock::now();
        physics.advance(bodies(),TimeDelta);
        physics.stats.physicsMs = SimulationStats::ms(start);
        // Deliver after all substeps, before any mesh is cut or removed.
        for (const auto& hit : physics.impacts)
        {
            int targets=0;
            for (auto* mesh:meshes)
                if (mesh->body && mesh->destructible &&
                    (mesh->body->id==hit.a || mesh->body->id==hit.b)) ++targets;
            for (auto* mesh : meshes)
            {
                if (!mesh->destructible || !mesh->body) continue;
                const auto id = mesh->body->id;
                if (id != hit.a && id != hit.b) continue;
                const auto n = id == hit.b ? hit.normal : -hit.normal;
                constexpr double unitsPerJoule = FractureSolver::unitsPerJoule;
                const double share=hit.loss/targets;
                const double motion=mesh->body->fixed ? .08*share : 0;
                // Do not queue subthreshold taps ahead of real impacts.
                const float energy=float((share-motion)*unitsPerJoule);
                if (energy<FractureSolver::minimumEnergy(mesh->material())) continue;
                mesh->destructible->contact(Physics::screen(hit.point),
                    {float(n.x),float(-n.y)},energy,
                    Physics::screen(id==hit.b?hit.centerB:hit.centerA),
                    id==hit.b?hit.angleB:hit.angleA,hit.impulse/targets,motion);
            }
        }
        const auto count = objects.size();
        for (std::size_t i = 0; i < count; ++i)
            if (auto* object = objects[i]) object->Tick(TimeDelta);
        const auto fracture = SimulationStats::Clock::now();
        DestructionSystem::ProcessImpacts(TimeDelta);
        physics.stats.fractureMs = SimulationStats::ms(fracture);
        for (auto* mesh : meshes) physics.stats.triangles += mesh->size();
        std::erase(objects, nullptr);
    }

    // Keep the ground and left edge fixed without moving any physics bodies.
    static void fitScene(sf::Vector2u size)
    {
        if (!size.x || !size.y) return;
        const float scale = std::max(float(window_width) / size.x, float(window_height) / size.y);
        const float height = size.y * scale;
        window->setView(sf::View(sf::FloatRect(0.f, window_height - height, size.x * scale, height)));
    }

    void Initialize()
    {
        ReloadConfig();
        window = std::make_unique<sf::RenderWindow>(
            sf::VideoMode(window_width, window_height), "PhysycsKursovaya - SFML 2.6.2",
            sf::Style::Default);
        window->setFramerateLimit(60);
    }

    static void handleEvent(const sf::Event& event)
    {
        if (event.type == sf::Event::Closed ||
            (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape))
        {
            window->close();
            return;
        }
        if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::F5)
            ReloadConfig();

        if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::F2)
            diagnostics = !diagnostics;
        if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::F3)
        {
            std::ofstream out("physics.csv");
            physics.exportState(out,bodies());
        }
        if (event.type == sf::Event::LostFocus)
        {
            IClickableObject::EndDrag();
            return;
        }
        if (event.type == sf::Event::MouseMoved)
        {
            IClickableObject::DragTo(window->mapPixelToCoords({event.mouseMove.x, event.mouseMove.y}));
            return;
        }

        const bool pressed = event.type == sf::Event::MouseButtonPressed;
        if (!pressed && event.type != sf::Event::MouseButtonReleased) return;

        if (event.mouseButton.button != sf::Mouse::Left) return;
        auto pos = window->mapPixelToCoords({event.mouseButton.x, event.mouseButton.y});
        if (!pressed && IClickableObject::DragTo(pos))
        {
            IClickableObject::EndDrag();
            return;
        }
        for (auto* object : clickable_objects)
        {
            if (pressed ? object->Click(pos) : object->Release(pos)) return;
        }
    }

    PhysObject& AddWall()
    {
        constexpr float width = 100, height = 1000;
        auto material=config.material;
        if (window && !material.texture)
        {
            sf::Image stone;
            stone.create(unsigned(width),unsigned(height));
            std::mt19937 noise(config.seed);
            for (unsigned y=0;y<unsigned(height);++y)
                for (unsigned x=0;x<unsigned(width);++x)
                {
                    const int shade=175+int(noise()%22)+(x<3?22:0)-(x>95?26:0);
                    stone.setPixel(x,y,sf::Color(sf::Uint8(shade+9),sf::Uint8(shade+4),sf::Uint8(shade-4)));
                }
            auto texture=std::make_shared<sf::Texture>();
            if (texture->loadFromImage(stone)) material.texture=texture;
        }
        auto wall = std::make_unique<PhysObject>(
            PhysObjectsFactory::GetRect(width,height,material));
        wall->body = Physics::Body::box({680/Physics::scale,height/(2*Physics::scale)},
            {width/Physics::scale,height/Physics::scale},800);
        wall->body->fixed = true;
        wall->Tick(0);
        wall->destructible.emplace().baseY = float(window_height);
        return SpawnPhysObject(std::move(wall));
    }

    void AddBuildings()
    {
        // Demonstration presets. Mass uses the projected area and sheet density.
        enum Kind { Wood, Stone, Glass };
        auto block=[](Kind kind,int x,int bottom,int w,int h) {
            auto material=config.material;
            const bool wood=kind==Wood, glass=kind==Glass;
            material.strength*=wood?.60f:glass?.32f:1.f;
            material.hardness=glass?.14f:material.hardness;
            material.retention*=wood?.87f:glass?1.f:.94f;
            if (window)
            {
                sf::Image image;
                image.create(w,h);
                std::mt19937 noise(config.seed+x);
                const sf::Color color=wood?sf::Color(201,131,64):
                    glass?sf::Color(94,192,211):sf::Color(156,165,179);
                for (int j=0;j<h;++j)
                    for (int i=0;i<w;++i)
                    {
                        int d=wood?int(9*std::sin((w>h?j:i)*1.8)+noise()%8):
                            glass?((i+j)%82<11?22:0):int(noise()%21)-10;
                        if (i<3 || j<3) d=38;
                        if (i>=w-3 || j>=h-3) d=-32;
                        image.setPixel(i,j,sf::Color(sf::Uint8(color.r+d),sf::Uint8(color.g+d),sf::Uint8(color.b+d)));
                    }
                auto texture=std::make_shared<sf::Texture>();
                if (texture->loadFromImage(image)) material.texture=texture;
            }
            auto& mesh=SpawnPhysObject(PhysObjectsFactory::GetRect(float(w),float(h),material));
            const double scale=Physics::scale;
            const double density=wood?650.:glass?2500.:2300.;
            mesh.body=Physics::Body::box({x/scale,(bottom+.5*h)/scale},
                {w/scale,h/scale},density*material.thickness*w*h/(scale*scale));
            mesh.body->fixed=bottom==0;
            mesh.body->restitution=.08;
            mesh.body->friction=.7;
            auto& component=mesh.destructible.emplace();
            if (!bottom) component.baseY=float(window_height);
            mesh.Tick(0);
        };
        block(Wood,550,0,44,270);
        block(Wood,658,0,44,270);
        block(Stone,604,270,176,38);
        block(Glass,604,308,76,84);
        block(Stone,778,0,56,460);
        block(Stone,942,0,56,460);
        block(Wood,860,460,244,44);
        block(Glass,810,504,48,150);
        block(Glass,910,504,48,150);
        block(Wood,860,654,164,34);
    }

    void Run()
    {
        fitScene(window->getSize());
        SceneView view;
        std::optional<Catapulta> launcher;
        const auto createScene = [&] {
            launcher.emplace().AnchorBottomLeft({0.f, float(window_height)});
            AddBuildings();
        };
        createScene();
        window->setKeyRepeatEnabled(false);
        sf::Clock tickClock;
        while (window && window->isOpen())
        {
            sf::Event event{};
            while (window->isOpen() && window->pollEvent(event))
            {
                if (event.type == sf::Event::Resized)
                    fitScene({event.size.width, event.size.height});
                if (event.type==sf::Event::KeyPressed) view.key(event.key.code);
                if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Space)
                    launcher->StartCharging();
                if (event.type == sf::Event::KeyReleased && event.key.code == sf::Keyboard::Space)
                    launcher->StartReturn();
                if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::R)
                {
                    // Reinstall the bucket's substep callback in the new world.
                    launcher.reset();
                    ClearPhysObjects();
                    physics=Physics::World{};
                    createScene();
                }
                handleEvent(event);
            }
            if (!window->isOpen()) break;

            const float TimeDelta = tickClock.restart().asSeconds();
            // Keep offline World::advance exact; limit catch-up only for live frames.
            const float budget=float(12*physics.step);
            const float dt=view.paused?(view.single?float(physics.step):0.f):
                std::min(TimeDelta*view.speed,budget);
            view.single=false;
            const double previousRender=physics.stats.renderMs;
            if (dt>0) Tick(dt);
            physics.stats.renderMs=previousRender;
            physics.stats.fps = TimeDelta>0 ? 1./TimeDelta : 0;
            physics.stats.dropped=view.paused?0:std::max(0.f,TimeDelta*view.speed-budget);
            if (!window || !window->isOpen()) break;

            const auto render = SimulationStats::Clock::now();
            window->clear(sf::Color(61, 83, 105));
            view.draw(*window,dt,TimeDelta,diagnostics);
            const auto cursor = window->mapPixelToCoords(sf::Mouse::getPosition(*window));
            for (auto* object : clickable_objects) object->Hover(cursor);
            if (diagnostics) physics.draw(*window,bodies());
            physics.stats.renderMs = SimulationStats::ms(render);
            window->display();
        }
        End();
    }

    void End()
    {
        ClearPhysObjects();
        physics=Physics::World{};
        window.reset();
    }
}
