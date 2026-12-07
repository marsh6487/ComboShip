#pragma once

#include "Types.h"

extern "C" {
#include "z64scene.h"
}

namespace Rando::MMSignShuffle {

struct Placement {
    RandoCheckId check;
    s16 scene;
    Vec3f home;
};

inline constexpr Placement Placements[] = {
#define MM_SIGN_PLACEMENT(id, scene, x, y, z) { id, scene, { x, y, z } },
#include "MMSignPlacements.inc"
#undef MM_SIGN_PLACEMENT
};

inline constexpr RandoCheckId Identify(s16 scene, const Vec3f& home) {
    constexpr float radius = 50.0f;
    float nearestDistanceSquared = radius * radius;
    RandoCheckId nearest = RC_UNKNOWN;
    for (const auto& placement : Placements) {
        if (placement.scene != scene) {
            continue;
        }
        const float dx = placement.home.x - home.x;
        const float dy = placement.home.y - home.y;
        const float dz = placement.home.z - home.z;
        const float distanceSquared = dx * dx + dy * dy + dz * dz;
        if (distanceSquared < nearestDistanceSquared) {
            nearest = placement.check;
            nearestDistanceSquared = distanceSquared;
        }
    }
    return nearest;
}

} // namespace Rando::MMSignShuffle
