#ifndef COMBO_SHADOW_PLAYER_DRAW_H
#define COMBO_SHADOW_PLAYER_DRAW_H

#include "../gameplay/PlayerGraphicsPreferences.h"

// Keep solid geometry opaque so already drawn rear surfaces cannot show
// through it. Leave the material alpha in the translucent pass available.
#define ShadowPlayer_Push(opa, xlu)                        \
    do {                                                   \
        gSPModelTintOpacityPush((opa)++, 90, 90, 90, 255); \
        gSPModelTintOpacityPush((xlu)++, 90, 90, 90, 166); \
    } while (0)

#define ShadowPlayer_Pop(opa, xlu)   \
    do {                             \
        gSPModelOpacityPop((opa)++); \
        gSPModelOpacityPop((xlu)++); \
    } while (0)

#endif
