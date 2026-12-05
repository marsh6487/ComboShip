#ifndef SSBB_THUNDER_JOLT_H
#define SSBB_THUNDER_JOLT_H

#include "z64.h"

// Thunder Jolt — bouncing electric ball projectile
// Spawned by Pikachu's SpecialN (B while still)
// Bounces along terrain, damages enemies on contact, disappears after timer/hit

typedef struct SSBBThunderJolt {
    Actor actor;
    ColliderSphere collider;
    s16 timer;
} SSBBThunderJolt;

void SSBBThunderJolt_Spawn(PlayState* play, Player* player);

#endif // SSBB_THUNDER_JOLT_H
