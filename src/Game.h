#ifndef GAME
#define GAME

#include "ClickableObject.h"
#include "Config.h"
#include "Physics.h"
#include "DrawableObject.h"
#include "ITickableObject.h"

#include <memory>
#include <vector>

class PhysObject;


namespace Game
{
    inline constexpr unsigned window_width = 1024;
    inline constexpr unsigned window_height = 768;

    extern std::unique_ptr<sf::RenderWindow> window;
    extern std::vector<IClickableObject*> clickable_objects;
    extern std::vector<IDrawableObject*> drawable_objects;

    void RegisterClickableObject(IClickableObject* obj);
    void RegisterDrawableObject(IDrawableObject* obj);
    void UnregisterClickableObject(IClickableObject* obj);
    void UnregisterDrawableObject(IDrawableObject* obj);

    extern Physics::World physics;
    extern double projectileRadius, projectileDensity;
    // SI: metres, metres per second, Y up. Replaces the previous projectile.
    void SpawnProjectile(sf::Vector2f position, sf::Vector2f velocity);

    void RegisterTickableObject(ITickableObject* obj);
    void UnregisterTickableObject(ITickableObject* obj);
    void Tick(float TimeDelta);

    // Registry includes externally owned meshes. Only spawned objects are owned here.
    const std::vector<PhysObject*>& GetPhysObjects();
    const std::vector<std::unique_ptr<PhysObject>>& SpawnedObjects();
    PhysObject& SpawnPhysObject(std::unique_ptr<PhysObject> mesh);
    PhysObject& SpawnPhysObject(PhysObject&& mesh);
    bool DestroyPhysObject(PhysObject& mesh);
    void ClearPhysObjects();
    PhysObject& AddWall();
    void AddBuildings();
    void Initialize();
    void Run();
    void End();
}

#endif // !GAME
