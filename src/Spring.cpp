#include "Spring.h"

#include <cmath>
#include <numbers>
#include <stdexcept>

Spring::Spring(sf::Vector2f a, sf::Vector2f b) : pointA(a), pointB(b)
{
    sf::Image pixel;
    pixel.create(1, 1, sf::Color(255, 164, 40));
    if (!texture.loadFromImage(pixel))
        throw std::runtime_error("Cannot create spring texture");

    sprite.setTexture(texture);
    sprite.setOrigin(0.f, 0.5f);
    UpdateSprite();
}

void Spring::SetA(sf::Vector2f a)
{
    if (pointA == a) return;
    pointA = a;
    UpdateSprite();
}

void Spring::SetB(sf::Vector2f b)
{
    if (pointB == b) return;
    pointB = b;
    UpdateSprite();
}

float Spring::CalcCurrentLength() const
{
	return std::hypot(pointB.x - pointA.x, pointB.y - pointA.y);
}

float Spring::CalcCurrentForce() const
{
     return SpringStiffness * (SpringBaseLength - CalcCurrentLength()); 
}



void Spring::UpdateSprite()
{
    const auto delta = pointB - pointA;
    sprite.setPosition(pointA);
    sprite.setScale(std::hypot(delta.x, delta.y), thickness);
    if (pointA != pointB)
        sprite.setRotation(std::atan2(delta.y, delta.x) * 180.f / std::numbers::pi_v<float>);
}

void Spring::Draw(sf::RenderWindow& window)
{
    if (pointA != pointB) window.draw(sprite);
}
