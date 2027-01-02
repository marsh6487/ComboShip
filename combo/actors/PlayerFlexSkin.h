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
bool PlayerFlexSkin_IsGerudoPoc14(void** skeleton, s32 matrixCount);
bool PlayerFlexSkin_LoadSeasonalRoot(struct PlayState* play, const void* actor, void** skeleton, const Vec3s* joints,
                                     Vec3f* anchor);
f32 PlayerFlexSkin_SeasonalGroundOffset(struct PlayState* play, void** skeleton, const Vec3s* joints,
                                        const Vec3f* position);
void PlayerFlexSkin_ApplySeasonalRoot(Vec3f* position, const Vec3s* base, f32 scaleXZ, f32 scaleY);
s32 PlayerFlexSkin_MatrixCount(const void* plan);
bool PlayerFlexSkin_PrepareSprings(const void* plan, struct PlayState* play, const void* actor, const Vec3s* joints,
                                   const MtxF* nativeMatrices, Vec3f* offsets);
void PlayerFlexSkin_BlendMatrix(const void* plan, s32 index, const MtxF* nativeMatrices, MtxF* result,
                                const Vec3f* springOffsets);
/* Native in-archive continuous Blender skin. Returns false on the legacy path. */
u32 PlayerFlexSkin_SourceSkinVersion(void);
void* PlayerFlexSkin_PrepareSource(const void* plan, struct PlayState* play, const void* actor, const Vec3s* joints,
                                   const MtxF* nativeMatrices, const Vec3f* springOffsets);
Gfx* PlayerFlexSkin_SourceLimb(const void* plan, void* frame, Gfx* weighted);
bool PlayerFlexSkin_HasSourceWrist(const void* plan, s32 limbIndex);
/* Weighted companions never replace equipment/hidden/first-person overrides. */
Gfx* PlayerFlexSkin_SelectLimb(const void* plan, s32 index, Gfx* selected, Gfx* original);
#ifdef __cplusplus
}
#endif
