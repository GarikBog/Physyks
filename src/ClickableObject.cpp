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
