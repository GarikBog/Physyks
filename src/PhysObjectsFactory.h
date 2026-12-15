#ifndef PHYS_OBJECT_FACTORY
#define PHYS_OBJECT_FACTORY

#include "PhysObject.h"

namespace PhysObjectsFactory
{
    // Both meshes are centered at (0, 0). Sizes are in world coordinates.
    [[nodiscard]] PhysObject GetBall(float radius, Material material);
    [[nodiscard]] PhysObject GetRect(float width, float height, Material material);
}

#endif // !PHYS_OBJECT_FACTORY