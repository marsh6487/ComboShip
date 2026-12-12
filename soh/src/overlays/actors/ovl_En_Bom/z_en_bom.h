#ifndef Z_EN_BOM_H
#define Z_EN_BOM_H

#include <libultraship/libultra.h>
#include "global.h"

struct EnBom;

typedef void (*EnBomActionFunc)(struct EnBom*, struct PlayState*);

typedef struct EnBom {
    /* 0x0000 */ Actor actor;
    /* 0x014C */ ColliderCylinder bombCollider;
    /* 0x0198 */ ColliderJntSph explosionCollider;
    /* 0x01B8 */ ColliderJntSphElement explosionColliderItems[1];
    /* 0x01F8 */ s16 timer;
    /* 0x01FA */ s16 flashSpeedScale;
    /* 0x01FC */ f32 flashIntensity;
    /* 0x0200 */ u8 bumpOn;
    /* 0x0202 */ s16 banjoEggSpawnParam;
    /* 0x0204 */ EnBomActionFunc actionFunc;
    u16 banjoEggVisualTicks;
    f32 banjoEggSparkleTicks;
} EnBom;

typedef enum {
    /* 0x00 */ BOMB_BODY,
    /* 0x01 */ BOMB_EXPLOSION,
    /* 0x424A */ BOMB_SPAWN_BANJO_EGG = 0x424A, // Normalized to BOMB_BODY in EnBom_Init.
    /* 0x424B */ BOMB_SPAWN_BANJO_FORWARD_EGG = 0x424B,
} EnBomType;

#endif
