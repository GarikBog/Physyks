#ifndef SPRING
#define SPRING

#include "DrawableObject.h"

class Spring final : public IDrawableObject
{
public:
    Spring(sf::Vector2f a = {}, sf::Vector2f b = {});
    void SetA(sf::Vector2f a);
    void SetB(sf::Vector2f b);
    sf::Vector2f GetA() const { return pointA; }
    sf::Vector2f GetB() const { return pointB; }
    void Draw(sf::RenderWindow& window) override;

private:
    void UpdateSprite();

    static constexpr float thickness = 8.f;
    sf::Vector2f pointA, pointB;
    sf::Texture texture;
    sf::Sprite sprite;
};

#endif // !SPRING
