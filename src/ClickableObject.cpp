#include "ClickableObject.h"
#include "Game.h"

IClickableObject::IClickableObject()
{
    Game::RegisterClickableObject(this);
}

IClickableObject::~IClickableObject()
{
    if (captured == this) captured = nullptr;
    Game::UnregisterClickableObject(this);
}

bool IClickableObject::Click(sf::Vector2f mouse_pos)
{
    if (!IsInClickBorder(mouse_pos)) return false;
    mousePosition = mouse_pos;
    OnClick();
    return true;
}

bool IClickableObject::DragTo(sf::Vector2f position)
{
    if (!captured) return false;
    captured->mousePosition = position;
    captured->OnPress();
    return true;
}

bool IClickableObject::EndDrag()
{
    if (!captured) return false;
    auto* object = captured;
    captured = nullptr;
    object->OnRelease();
    return true;
}

bool IClickableObject::Release(sf::Vector2f mouse_pos)
{
    if (captured == this)
    {
        DragTo(mouse_pos);
        return EndDrag();
    }
    if (!IsInClickBorder(mouse_pos)) return false;
    OnRelease();
    return true;
}

bool IClickableObject::Hover(sf::Vector2f mouse_pos)
{
    const bool inside = IsInClickBorder(mouse_pos);
    if (inside == bIsHover) return inside;

    bIsHover = inside;
    if (inside) OnHover();
    else OnUnhover();
    return inside;
}
