#include "ClickableObject.h"

#include "Game.h"

IClickableObject::IClickableObject()
{
	Game::RegisterClickableObject(this);
}

IClickableObject::~IClickableObject()
{
	Game::UnregisterClickableObject(this);
}

bool IClickableObject::Click(sf::Vector2f& mouse_pos)
{
	return false;
}

bool IClickableObject::Release(sf::Vector2f& mouse_pos)
{
	return false;
}

bool IClickableObject::Hover(sf::Vector2f& mouse_pos)
{
	return false;
}

