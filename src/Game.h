#ifndef GAME
#define GAME

#include <vector>
#include "Config.h"
#include "ClickableObject.h"
#include "DrawableObject.h"

namespace Game
{
	extern std::vector<IClickableObject*> clickable_objects;
	extern std::vector<IDrawableObject*> drawable_objects;


	void RegisterClickableObject(IClickableObject* obj);
	void RegisterDrawableObject(IDrawableObject* obj);
	void UnregisterClickableObject(IClickableObject* obj);
	void UnregisterDrawableObject(IDrawableObject* obj);


	inline const int window_width = 800;
	inline const int window_height = 600;

	extern sf::RenderWindow* window;

	void Initialize();
	void Run();
	void End();

}
#endif // !GAME
