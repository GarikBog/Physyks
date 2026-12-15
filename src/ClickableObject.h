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

    virtual bool IsInClickBorder(sf::Vector2f mouse_pos) const = 0;

    bool Click(sf::Vector2f mouse_pos);
    bool Release(sf::Vector2f mouse_pos);
    bool Hover(sf::Vector2f mouse_pos);

    static bool DragTo(sf::Vector2f position);
    static bool EndDrag();

    virtual void OnClick() = 0;
    virtual void OnPress() = 0;
    virtual void OnRelease() = 0;
    virtual void OnHover() = 0;
    virtual void OnUnhover() = 0;

protected:
    void CaptureMouse() { captured = this; }
    sf::Vector2f mousePosition{};

private:
    inline static IClickableObject* captured = nullptr;
    bool bIsHover = false;
};

#endif // !CLICKABLE_OBJECT
