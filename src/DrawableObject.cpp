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
	for (sf::Sprite* sprite : sprites_to_draw) {
		window.draw(*sprite);
	}
}

void IDrawableObject::AddDrawableSprite(sf::Sprite* sprite)
{
	sprites_to_draw.push_back(sprite);
}

void IDrawableObject::RemoveDrawableSprite(sf::Sprite* sprite)
{
	auto it = std::find(sprites_to_draw.begin(), sprites_to_draw.end(), sprite);

	if (it != sprites_to_draw.end()) sprites_to_draw.erase(it);
}
