#ifndef DRAWABLE_OBJECT
#define DRAWABLE_OBJECT


#include <SFML/Graphics.hpp>
#include <vector>

class IDrawableObject
{
public:
	IDrawableObject();
	~IDrawableObject();

	virtual void Draw(sf::RenderWindow& window);
protected:
	void AddDrawableSprite(sf::Sprite* sprite);
	void RemoveDrawableSprite(sf::Sprite* sprite);
private:
	std::vector<sf::Sprite* > sprites_to_draw;
};

#endif // !DRAWABLE_OBJECT
