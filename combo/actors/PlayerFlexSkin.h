#pragma once
#include "z64animation.h"

#define PLAYER_JIGGLE_PHYSICS_CVAR "gEnhancements.PlayerJigglePhysics"
#define PLAYER_SKIN_MAX_SPRINGS 8

#ifdef __cplusplus
extern "C" {
#endif
/* Opt-in player-only sidecar; ordinary skeletons keep their rigid Flex path. */
const void* PlayerFlexSkin_GetPlan(void** skeleton, s32 matrixCount);
void PlayerFlexSkin_ClearCache(void);
s32 PlayerFlexSkin_MatrixCount(const void* plan);
bool PlayerFlexSkin_PrepareSprings(const void* plan, struct PlayState* play, const void* actor, const Vec3s* joints,
                                   const MtxF* nativeMatrices, Vec3f* offsets);
void PlayerFlexSkin_BlendMatrix(const void* plan, s32 index, const MtxF* nativeMatrices, MtxF* result,
                                const Vec3f* springOffsets);
/* Weighted companions never replace equipment/hidden/first-person overrides. */
Gfx* PlayerFlexSkin_SelectLimb(const void* plan, s32 index, Gfx* selected, Gfx* original);
#ifdef __cplusplus
}
#endif
