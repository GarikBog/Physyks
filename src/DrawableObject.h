#ifndef DRAWABLE_OBJECT
#define DRAWABLE_OBJECT


#include <SFML/Graphics.hpp>
#include <vector>

class IDrawableObject
{
public:
	IDrawableObject();
	virtual ~IDrawableObject();

	virtual void Draw(sf::RenderWindow& window);
protected:
};

#endif // !DRAWABLE_OBJECT
