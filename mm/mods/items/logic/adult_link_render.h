/*
 * adult_link_render.h - "Adult mode" for the Time Gate item (Skijer's NEI).
 *
 * Renders OoT's ADULT Link skeleton in place of MM's human Link, VISUAL + collider only.
 * MM has no age system (gSaveContext.save.linkAge is always 0), so this is a self-owned
 * persistent toggle stored in the NEI save (NeiSaveData::timeGateAdultMode). The Time Gate
 * item flips it; the render reads it every frame.
 *
 * Technique (mirrors soh/mods/transformation_masks/garo_hybrid_render.cpp, adapted to 2ship's
 * un-indexed oot.o2r): the OoT adult skeleton header is loaded already-parsed via
 * MmAssets_LoadFromOotArchive, and each limb's display list is swapped for a self-contained,
 * deep-patched Gfx* via OotAssets_LoadGfxDirect. It is drawn at the player's world pos, posed
 * by MM's OWN jointTable 1:1 (OoT adult Link and MM human Link share the same 21-limb Flex/LOD
 * hierarchy). Vanilla Link is hidden the same way the SM64 Mario expansion hides it (early
 * return at the top of Player_Draw).
 *
 * This is intended as the first, reusable instance of a general "custom player form" render.
 */
#ifndef ADULT_LINK_RENDER_H
#define ADULT_LINK_RENDER_H

#ifdef __cplusplus
extern "C" {
#endif

#include "z64.h"

// Flip the persistent adult-mode flag (called from the Time Gate "Yes" branch). Persists in save.
void AdultLink_Toggle(void);

// Set the persistent age and invalidate the cached model when it changes.
void AdultLink_SetAdultMode(s32 adult);

// 1 if adult mode is currently ON (reads Nei_Save()->timeGateAdultMode).
s32 AdultLink_IsActive(void);

// Resolve the arm rig against the overlay used for local drawing.
void** AdultLink_GetDrawSkeleton(const Player* player);

// Read-only fit query for the local overlay's ready human rig; peers use their native rig.
s32 AdultLink_UsesAdultPresentation(const Player* player);

// Ordinary local adult rig, including alternate adult assets (Din). Excludes custom forms and
// higher-priority replacement renderers.
s32 AdultLink_UsesAdultItemPresentation(const Player* player);
// World-space size and translation of that rig; call only after the eligibility query.
f32 AdultLink_GetItemPresentationHeight(void);
f32 AdultLink_GetItemPresentationYOffset(void);

// 1 if we should DRAW adult Link and HIDE vanilla Link this frame (active AND the OoT model is
// loaded/ready). Returns 0 when oot.o2r isn't available so the game falls back to vanilla Link.
s32 AdultLink_ShouldHide(void);

// Submit the OoT adult Link skeleton into POLY_OPA. Call from the top of Player_Draw.
void AdultLink_Draw(PlayState* play, Player* player);

// Read-only medallion draw state for the actual adult/seasonal skeleton. A
// per-draw value pairs the two native streams and never updates a spell.
typedef struct {
    Vec3f echoTarget;
    s16 echoYaw;
    u8 bodyMaterial;
    u8 bodyOpacity;
    u8 cosmeticFlags;
    u8 echoMaterial;
    u8 echoOpacity;
    u8 eligible;
    u8 localBody;
    u8 stoneVisible;
    u8 stoneCaustics;
} AdultMedallionDrawScope;

void Player_AdultMedallionResolve(PlayState* play, Player* player, s32 thirdPerson, AdultMedallionDrawScope* scope);
void Player_AdultMedallionPush(PlayState* play, const AdultMedallionDrawScope* scope);
void Player_AdultMedallionFinish(PlayState* play, Player* player, const AdultMedallionDrawScope* scope);
void Player_AdultMedallionDrawEcho(PlayState* play, Player* player, const FlexSkeletonHeader* rig,
                                   const AdultMedallionDrawScope* scope, OverrideLimbDrawFlex echoLimb);

// Returns the optional hand-local string for the current adult seasonal bow.
Gfx* AdultLink_GetSeasonalBowString(PlayState* play, Player* player);

// Per-frame: force the body collider to adult height while active (the physics skeleton stays
// child, so the auto-computed height would stay child otherwise). Call from CustomItems_Update.
void AdultLink_UpdateCollider(Player* player);

#ifdef __cplusplus
}
#endif

#endif // ADULT_LINK_RENDER_H
