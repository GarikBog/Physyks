#include "Game.h"
#include "PhysObjectsFactory.h"

#include <SFML/System/Clock.hpp>
#include <algorithm>
#include "Catapulta.h"

namespace Game
{
    std::unique_ptr<sf::RenderWindow> window;
    std::vector<IClickableObject*> clickable_objects;
    std::vector<IDrawableObject*> drawable_objects;

    void RegisterClickableObject(IClickableObject* obj) { clickable_objects.push_back(obj); }
    void RegisterDrawableObject(IDrawableObject* obj) { drawable_objects.push_back(obj); }
    void UnregisterClickableObject(IClickableObject* obj) { std::erase(clickable_objects, obj); }
    void UnregisterDrawableObject(IDrawableObject* obj) { std::erase(drawable_objects, obj); }

    void SpawnProjectile(sf::Vector2f position, sf::Vector2f velocity)
    {
        auto ball = new PhysObject(PhysObjectsFactory::GetBall(10.f, Material{}));
        ball->setPosition(position);
        //ball->setVelocity(velocity);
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

    void Tick(float TimeDelta)
    {
        auto& objects = tickableObjects();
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

    void Run()
    {
        auto ct = new Catapulta();
        ct->SetPosition({ 400,300 });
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
            for (auto* object : clickable_objects) object->Hover(cursor);
            window->display();
        }
        End();
    }

    void End()
    {
        window.reset();
    }
}
