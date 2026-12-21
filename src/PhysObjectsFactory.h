#ifndef PHYS_OBJECTS_FACTORY
#define PHYS_OBJECTS_FACTORY

#include "PhysObject.h"

namespace PhysObjectsFactory
{
    // Meshes are centered at (0, 0). Sizes are in world coordinates.
    [[nodiscard]] PhysObject GetBall(float radius, Material material);
    [[nodiscard]] PhysObject GetRect(float width, float height, Material material);
    // Total length includes the bowl and the handle. All dimensions scale together.
    [[nodiscard]] PhysObject GetCatapultaAttackPart(Material material, float totalLength = 420.f);
}

#endif // !PHYS_OBJECTS_FACTORY
