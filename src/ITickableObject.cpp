#include "ITickableObject.h"
#include "Game.h"

ITickableObject::ITickableObject()
{
    Game::RegisterTickableObject(this);
}

ITickableObject::~ITickableObject()
{
    Game::UnregisterTickableObject(this);
}
