#include "DrawableObject.h"
#include "Game.h"

#include <algorithm>


IDrawableObject::IDrawableObject()
{
	Game::RegisterDrawableObject(this);
}

IDrawableObject::~IDrawableObject()
{
	Game::UnregisterDrawableObject(this);
}

void IDrawableObject::Draw(sf::RenderWindow& window)
{
}

