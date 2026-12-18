#include "Game.h"
#include "PhysObjectsFactory.h"

#include <SFML/System/Clock.hpp>
#include <algorithm>
#include <fstream>

#include "Catapulta.h"
#include "DestructionSystem.h"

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

    static std::unique_ptr<PhysObject>& projectile()
    {
        static std::unique_ptr<PhysObject> shot;
        return shot;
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
        projectile() = std::move(shot);
    }

    static std::vector<ITickableObject*>& tickableObjects()
    {
        static std::vector<ITickableObject*> objects;
        return objects;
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

    static std::vector<PhysObject*> meshes;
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
        physics.advance(bodies(),TimeDelta);
        // Deliver after all substeps, before any mesh is cut or removed.
        for (const auto& hit : physics.impacts)
        {
            for (auto* mesh : meshes)
            {
                if (!mesh->destructible || !mesh->body) continue;
                const auto id = mesh->body->id;
                if (id != hit.a && id != hit.b) continue;
                const auto n = id == hit.b ? hit.normal : -hit.normal;
                constexpr double unitsPerJoule = 0.08;
                mesh->destructible->Hit(Physics::screen(hit.point),
                    {float(n.x),float(-n.y)},float(hit.loss*unitsPerJoule));
            }
        }
        const auto count = objects.size();
        for (std::size_t i = 0; i < count; ++i)
            if (auto* object = objects[i]) object->Tick(TimeDelta);
        std::erase(objects, nullptr);
    }

    void Initialize()
    {
        ReloadConfig();
        window = std::make_unique<sf::RenderWindow>(
            sf::VideoMode(window_width, window_height), "PhysycsKursovaya - SFML 2.6.2",
            sf::Style::Titlebar | sf::Style::Close);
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

    PhysObject& AddWall(DestructionSystem& scene)
    {
        constexpr float width = 100, height = 340;
        auto wall = std::make_unique<PhysObject>(
            PhysObjectsFactory::GetRect(width,height,config.material));
        wall->body = Physics::Body::box({680/Physics::scale,height/(2*Physics::scale)},
            {width/Physics::scale,height/Physics::scale},800);
        wall->body->fixed = true;
        wall->Tick(0);
        return scene.add(std::move(wall),float(window_height));
    }

    void Run()
    {
        Catapulta launcher;
        launcher.SetPosition({ 365,520 });
        DestructionSystem scene;
        AddWall(scene);
        window->setKeyRepeatEnabled(false);
        sf::Clock tickClock;
        while (window && window->isOpen())
        {
            sf::Event event{};
            while (window->isOpen() && window->pollEvent(event))
            {
                if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Space)
                    launcher.StartCharging();
                if (event.type == sf::Event::KeyReleased && event.key.code == sf::Keyboard::Space)
                    launcher.StartReturn();
                if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::R)
                {
                    projectile().reset();
                    scene.clear();
                    AddWall(scene);
                }
                handleEvent(event);
            }
            if (!window->isOpen()) break;

            const float TimeDelta = tickClock.restart().asSeconds();
            Tick(TimeDelta);
            if (!window || !window->isOpen()) break;

            window->clear(sf::Color(61, 83, 105));
            for (auto* object : drawable_objects) object->Draw(*window);
            const auto cursor = window->mapPixelToCoords(sf::Mouse::getPosition(*window));
            for (auto* object : clickable_objects) object->Hover(cursor);
            if (diagnostics) physics.draw(*window,bodies());
            window->display();
        }
        End();
    }

    void End()
    {
        projectile().reset();
        window.reset();
    }
}
