#pragma once

#include <SFML/Graphics.hpp>

class IDrawableObject
{
public:
    IDrawableObject();
    virtual ~IDrawableObject();
    IDrawableObject(const IDrawableObject&) = delete;
    IDrawableObject& operator=(const IDrawableObject&) = delete;

    virtual void Draw(sf::RenderWindow&) {}
};
