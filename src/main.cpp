#include <SFML/Graphics.hpp>

int main()
{
    sf::RenderWindow window(
        sf::VideoMode(960, 640),
        "PhysycsKursovaya - SFML 2.6.2",
        sf::Style::Titlebar | sf::Style::Close);
    window.setFramerateLimit(60);

    sf::CircleShape projectile(32.f);
    projectile.setOrigin(32.f, 32.f);
    projectile.setPosition(480.f, 320.f);
    projectile.setFillColor(sf::Color(50, 130, 220));

    while (window.isOpen())
    {
        sf::Event event{};
        while (window.pollEvent(event))
        {
            if (event.type == sf::Event::Closed ||
                (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape))
            {
                window.close();
            }
        }

        if (!window.isOpen())
        {
            break;
        }

        window.clear(sf::Color(235, 240, 245));
        window.draw(projectile);
        window.display();
    }

    return 0;
}
