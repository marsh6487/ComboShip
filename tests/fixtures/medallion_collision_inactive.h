#pragma once

/*
 * Boundary doubles for native collision fixtures that never enter an alternate
 * SW97 form or register its attack colliders. Ordinary AT/AC/OC must pass all
 * medallion gates; active form targeting and phasing are tested separately by
 * the Zephyr, Nightstalker and Pyreborn action/native suites.
 *
 * Set MEDALLION_COLLISION_FIXTURE_EXTERNAL only when linking the production
 * collision translation unit separately. Extracted single-TU fixtures use
 * internal linkage so they cannot accidentally export game runtime symbols.
 */
#ifdef MEDALLION_COLLISION_FIXTURE_EXTERNAL
#define MEDALLION_COLLISION_FIXTURE_LINKAGE
#else
#define MEDALLION_COLLISION_FIXTURE_LINKAGE static inline
#endif

MEDALLION_COLLISION_FIXTURE_LINKAGE int Zephyr_CollisionTargetAllowed(PlayState* play, Collider* at, Actor* target) {
    (void)play;
    (void)at;
    (void)target;
    return 1;
}

MEDALLION_COLLISION_FIXTURE_LINKAGE int Nightstalker_CollisionTargetAllowed(PlayState* play, Collider* at, Actor* target) {
    (void)play;
    (void)at;
    (void)target;
    return 1;
}

MEDALLION_COLLISION_FIXTURE_LINKAGE int Pyreborn_CollisionTargetAllowed(PlayState* play, Collider* at, Actor* target) {
    (void)play;
    (void)at;
    (void)target;
    return 1;
}

MEDALLION_COLLISION_FIXTURE_LINKAGE int Nightstalker_CollisionOverlapAllowed(PlayState* play, Actor* left, Actor* right) {
    (void)play;
    (void)left;
    (void)right;
    return 1;
}

#undef MEDALLION_COLLISION_FIXTURE_LINKAGE
