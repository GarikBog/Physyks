#include "Game.h"
#include "PhysObjectsFactory.h"

#include <SFML/System/Clock.hpp>
#include <algorithm>
#include <fstream>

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

    static std::vector<Physics::Body*> bodies()
    {
        std::vector<Physics::Body*> result;
        for (auto* object : tickableObjects())
            if (auto* mesh = dynamic_cast<PhysObject*>(object); mesh && mesh->body)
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
        const bool pressed = event.type == sf::Event::MouseButtonPressed;
        if (!pressed && event.type != sf::Event::MouseButtonReleased) return;

        auto pos = window->mapPixelToCoords({event.mouseButton.x, event.mouseButton.y});
        for (auto* object : clickable_objects)
        {
            if (pressed && object->Click(pos)) return object->OnClick();
            if (!pressed && object->Release(pos)) return object->OnRelease();
        }
    }

    void Run()
    {

        Material stone;
        stone.hardness = 0.8f;
        stone.strength = 0.9f;
		auto texture = std::make_shared<sf::Texture>();
        if (texture->loadFromFile("../assets/stone.jpg"))
            stone.texture = texture;

        auto ball = PhysObjectsFactory::GetBall(50.f, stone);
        //auto rect = PhysObjectsFactory::GetRect(200.f, 100.f, stone);

        ball.setPosition({400.f, 300.f});   

        sf::Clock tickClock;
        while (window && window->isOpen())
        {
            sf::Event event{};
            while (window->isOpen() && window->pollEvent(event)) handleEvent(event);
            if (!window->isOpen()) break;

            const float TimeDelta = tickClock.restart().asSeconds();
            Tick(TimeDelta);
            if (!window || !window->isOpen()) break;

            window->clear(sf::Color(235, 240, 245));
            for (auto* object : drawable_objects) object->Draw(*window);
            const auto cursor = window->mapPixelToCoords(sf::Mouse::getPosition(*window));
            for (auto* object : clickable_objects)
            {
                auto pos = cursor;
                if (object->Hover(pos)) object->OnHover();
                else object->OnUnhover();
            }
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
