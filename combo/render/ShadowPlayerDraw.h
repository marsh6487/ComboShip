#ifndef COMBO_SHADOW_PLAYER_DRAW_H
#define COMBO_SHADOW_PLAYER_DRAW_H

#define SHADOW_PLAYER_CVAR "gEnhancements.ShadowPlayer"
#define SHADOW_PLAYER_LABEL "Shadow Player"

#define ShadowPlayer_Push(opa, xlu)                         \
    do {                                                   \
        gSPModelTintOpacityPush((opa)++, 88, 68, 121, 166); \
        gSPModelTintOpacityPush((xlu)++, 88, 68, 121, 166); \
    } while (0)

#define ShadowPlayer_Pop(opa, xlu)        \
    do {                                \
        gSPModelOpacityPop((opa)++);     \
        gSPModelOpacityPop((xlu)++);     \
    } while (0)

#endif
