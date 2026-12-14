#include "Game.h"

#include <algorithm>

namespace Game
{
    sf::RenderWindow* window = nullptr;
    std::vector<IClickableObject*> clickable_objects;
    std::vector<IDrawableObject*> drawable_objects;
}

void Game::RegisterClickableObject(IClickableObject* obj)
{
	clickable_objects.push_back(obj);
}

void Game::UnregisterClickableObject(IClickableObject* obj)
{
	auto it = std::find(clickable_objects.begin(), clickable_objects.end(), obj);
	if (it != clickable_objects.end())
		clickable_objects.erase(it);
}

void Game::RegisterDrawableObject(IDrawableObject* obj)
{
	drawable_objects.push_back(obj);
}

void Game::UnregisterDrawableObject(IDrawableObject* obj)
{
	auto it = std::find(drawable_objects.begin(), drawable_objects.end(), obj);
	if (it != drawable_objects.end())
		drawable_objects.erase(it);
}

void Game::Initialize()
{
	ReloadConfig();
	window = new sf::RenderWindow(
		sf::VideoMode(window_width, window_height),
		"PhysycsKursovaya - SFML 2.6.2",
		sf::Style::Titlebar | sf::Style::Close);
	window->setFramerateLimit(60);
}

void Game::Run()
{
    if (!window) return;

    while (window->isOpen())
    {
        sf::Event event{};
        while (window->pollEvent(event))
        {
            if (event.type == sf::Event::Closed ||
                (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape))
            {
                window->close();
                
            }
            else if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::F5)
            {
                ReloadConfig();
            }
            else if (event.type == sf::Event::MouseButtonPressed)
            {
                sf::Vector2f mouse_pos(event.mouseButton.x, event.mouseButton.y);
                for (const auto& obj : clickable_objects)
                {
                    if (obj->Click(mouse_pos))
                    {
                        obj->OnClick();
                        break;
                    }
                }
            }
            else if (event.type == sf::Event::MouseButtonReleased)
            {
                sf::Vector2f mouse_pos(event.mouseButton.x, event.mouseButton.y);
                for (const auto& obj : clickable_objects)
                {
                    if (obj->Release(mouse_pos))
                    {
                        obj->OnRelease();
                        break;
                    }
                }
            }
        }

        if (!window->isOpen())
        {
            break;
        }

        window->clear(sf::Color(235, 240, 245));
        for (const auto& obj : drawable_objects)
        {
            obj->Draw(*window);
        }
        for (const auto& obj : clickable_objects)
        {
            sf::Vector2f mouse_pos = static_cast<sf::Vector2f>(sf::Mouse::getPosition(*window));
            if (obj->Hover(mouse_pos))
            {
                obj->OnHover();
            }
            else
            {
                obj->OnUnhover();
            }
		}
        window->display();
    }
    End();
}

void Game::End()
{
	delete window;
	window = nullptr;
}
