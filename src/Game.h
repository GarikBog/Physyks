#pragma once

#include "ClickableObject.h"
#include "Config.h"
#include "DrawableObject.h"

#include <memory>
#include <vector>

namespace Game
{
    inline constexpr unsigned window_width = 800;
    inline constexpr unsigned window_height = 600;

    extern std::unique_ptr<sf::RenderWindow> window;
    extern std::vector<IClickableObject*> clickable_objects;
    extern std::vector<IDrawableObject*> drawable_objects;

    void RegisterClickableObject(IClickableObject* obj);
    void RegisterDrawableObject(IDrawableObject* obj);
    void UnregisterClickableObject(IClickableObject* obj);
    void UnregisterDrawableObject(IDrawableObject* obj);

    void Initialize();
    void Run();
    void End();
}
