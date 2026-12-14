#ifndef CLICKABLE_OBJECT
#define CLICKABLE_OBJECT

#include <SFML/Graphics.hpp>

class IClickableObject
{
public:

	IClickableObject();
	virtual ~IClickableObject();

	virtual bool Click(sf::Vector2f& mouse_pos);
	virtual bool Release(sf::Vector2f& mouse_pos);
	virtual bool Hover(sf::Vector2f& mouse_pos);

	virtual void OnClick() = 0;
	virtual void OnPress() = 0;
	virtual void OnRelease() = 0;
	virtual void OnHover() = 0;
	virtual void OnUnhover() = 0;
};
#endif // !CLICKABLE_OBJECT
