#ifndef COMBO_SHADOW_PLAYER_SHIMMER_H
#define COMBO_SHADOW_PLAYER_SHIMMER_H

#include "../gameplay/PlayerGraphicsPreferences.h"
#include <libultraship/bridge/resourcebridge.h>

static void ShadowPlayer_DrawShimmer(PlayState* play, Player* player, void (*setupTranslucent)(GraphicsContext*),
                                     const char* swordBeamCvar, s32 shadowPlayer) {
    const s32 shimmerStyle = shadowPlayer ? SWORD_BEAM_SHADOW : SwordBeam_GetStyle(swordBeamCvar);
    if (shimmerStyle == SWORD_BEAM_OFF || ResourceGetDataByName(gEffSparklesDL) == NULL) {
        return;
    }

    const f32 height = Player_GetHeight(player);
    Vec3f waist = player->bodyPartsPos[PLAYER_BODYPART_WAIST];
    Vec3f head = player->bodyPartsPos[PLAYER_BODYPART_HEAD];
    const f32 torsoSize = Math_Vec3f_DistXYZ(&waist, &head);
    if (torsoSize < height * 0.15f || torsoSize > height ||
        Math_Vec3f_DistXYZ(&head, &player->actor.world.pos) > height * 1.5f) {
        // Replacement models and scene entry can leave these limb positions unset.
        waist = head = player->actor.world.pos;
        waist.y += height * 0.50f;
        head.y += height * 0.95f;
    }

    GraphicsContext* gfxCtx = play->state.gfxCtx;
    OPEN_DISPS(gfxCtx);
    setupTranslucent(gfxCtx);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_FOG | G_LIGHTING | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    Matrix_Push();

    // Stagger the native sparkle's growth and fade so several motes stay visible.
    const u32 frame = play->gameplayFrames;
    for (u32 i = 0; i < 8; ++i) {
        const u32 phase = (frame + i * 11) & 63;
        const f32 pulse = Math_SinS((s16)(phase * 0x200));
        if (pulse <= 0.0f) {
            continue;
        }
        const s16 angle = (s16)(frame * 0x1C0 + i * 0x2000);
        const f32 level = ((i * 3) % 8) * 0.19f - 0.65f + phase * 0.006f;
        const f32 radius = height * (0.31f + 0.07f * pulse);
        const f32 size = (height / 56.0f) * (0.045f + 0.075f * pulse);
        const u8 alpha = (u8)(240.0f * pulse);

        Matrix_Translate(waist.x + (head.x - waist.x) * level + Math_CosS(angle) * radius,
                         waist.y + (head.y - waist.y) * level,
                         waist.z + (head.z - waist.z) * level + Math_SinS(angle) * radius, MTXMODE_NEW);
        Matrix_Mult(&play->billboardMtxF, MTXMODE_APPLY);
        Matrix_Scale(size, size, 1.0f, MTXMODE_APPLY);
        MtxF spriteMatrix;
        Matrix_Get(&spriteMatrix);
        Mtx* mtx = SkinMatrix_MtxFToNewMtx(gfxCtx, &spriteMatrix);
        if (mtx == NULL) {
            break;
        }

        Color_RGB8 prim = { 174, 237, 255 };
        Color_RGB8 env = { 18, 105, 255 };
        if (shimmerStyle == SWORD_BEAM_SHADOW) {
            // Give the darker motes a red edge so they read against the black silhouette.
            prim = (i % 3 == 1) ? (Color_RGB8){ 48, 6, 19 } : (Color_RGB8){ 255, 54, 79 };
            env = (i % 3 == 1) ? (Color_RGB8){ 188, 27, 55 } : (Color_RGB8){ 40, 0, 12 };
        }
        gDPPipeSync(POLY_XLU_DISP++);
        gSPMatrix(POLY_XLU_DISP++, mtx, G_MTX_PUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gDPSetPrimColor(POLY_XLU_DISP++, 0x80, 0x80, prim.r, prim.g, prim.b, alpha);
        gDPSetEnvColor(POLY_XLU_DISP++, env.r, env.g, env.b, 0);
        gSPDisplayList(POLY_XLU_DISP++, (Gfx*)gEffSparklesDL);
        gSPPopMatrix(POLY_XLU_DISP++, G_MTX_MODELVIEW);
    }

    Matrix_Pop();
    setupTranslucent(gfxCtx);
    CLOSE_DISPS(gfxCtx);
}

#endif
