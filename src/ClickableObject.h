#ifndef CLICKABLE_OBJECT
#define CLICKABLE_OBJECT

#include <SFML/System/Vector2.hpp>

class IClickableObject
{
public:
    IClickableObject();
    virtual ~IClickableObject();
    IClickableObject(const IClickableObject&) = delete;
    IClickableObject& operator=(const IClickableObject&) = delete;

    virtual bool Click(sf::Vector2f&) { return false; }
    virtual bool Release(sf::Vector2f&) { return false; }
    virtual bool Hover(sf::Vector2f&) { return false; }

    virtual void OnClick() = 0;
    virtual void OnPress() = 0;
    virtual void OnRelease() = 0;
    virtual void OnHover() = 0;
    virtual void OnUnhover() = 0;
};

#endif // !CLICKABLE_OBJECT
