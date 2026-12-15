#include "DrawableObject.h"
#include "Game.h"

IDrawableObject::IDrawableObject()
{
    Game::RegisterDrawableObject(this);
}

IDrawableObject::~IDrawableObject()
{
    Game::UnregisterDrawableObject(this);
}
