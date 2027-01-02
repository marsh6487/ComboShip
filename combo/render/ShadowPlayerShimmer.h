#ifndef COMBO_SHADOW_PLAYER_SHIMMER_H
#define COMBO_SHADOW_PLAYER_SHIMMER_H

#include "../gameplay/PlayerGraphicsPreferences.h"
#include <libultraship/bridge/resourcebridge.h>

void FrameInterpolation_RecordOpenChild(const void* key, int id);
void FrameInterpolation_RecordCloseChild(void);

static void ShadowPlayer_DrawShimmer(PlayState* play, Player* player, void (*setupTranslucent)(GraphicsContext*),
                                     const char* swordBeamCvar, s32 shadowPlayer) {
#ifdef dgDust5Tex
    const char* hazeTexture = gDust5Tex;
#else
    const char* hazeTexture = gEffDust5Tex;
#endif
    const s32 shimmerStyle = shadowPlayer ? SWORD_BEAM_SHADOW : SwordBeam_GetStyle(swordBeamCvar);
    const s32 useHaze = shadowPlayer && ResourceGetDataByName(hazeTexture) != NULL;
    if (shimmerStyle == SWORD_BEAM_OFF || (!useHaze && ResourceGetDataByName(gEffSparklesDL) == NULL)) {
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

    if (useHaze) {
        static Vtx hazeQuad[] = {
            VTX(-100, -100, 0, 0, 1024, 255, 255, 255, 255),
            VTX(100, -100, 0, 1024, 1024, 255, 255, 255, 255),
            VTX(100, 100, 0, 1024, 0, 255, 255, 255, 255),
            VTX(-100, 100, 0, 0, 0, 255, 255, 255, 255),
        };
        gDPPipeSync(POLY_XLU_DISP++);
        gDPSetCycleType(POLY_XLU_DISP++, G_CYC_1CYCLE);
        gDPSetRenderMode(POLY_XLU_DISP++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
        gDPSetAlphaCompare(POLY_XLU_DISP++, G_AC_NONE);
        gDPSetCombineMode(POLY_XLU_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
        gSPTexture(POLY_XLU_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
        gDPLoadTextureBlock(POLY_XLU_DISP++, hazeTexture, G_IM_FMT_I, G_IM_SIZ_8b, 32, 32, 0, G_TX_CLAMP, G_TX_CLAMP, 5,
                            5, G_TX_NOLOD, G_TX_NOLOD);
        static const u8 hazeSlots[6] = { 0 };
        for (u32 i = 0; i < ARRAY_COUNT(hazeSlots); ++i) {
            const u32 clock = play->gameplayFrames + i * 13;
            const f32 age = (clock % 78) / 78.0f;
            const f32 fade = Math_SinS((s16)(age * 0x8000));
            const f32 level = age * 1.85f - 0.62f;
            const s16 phase = (s16)(i * 0x2AAA + (s32)(age * 0x2200));
            const f32 radius = height * (0.23f + 0.13f * age);
            const f32 width = height * (0.0011f + 0.0009f * age);
            const u8 alpha = (u8)(64.0f * fade * fade);

            FrameInterpolation_RecordOpenChild(&hazeSlots[i], clock / 78);
            Matrix_Translate(waist.x + (head.x - waist.x) * level + Math_CosS(phase) * radius,
                             waist.y + (head.y - waist.y) * level,
                             waist.z + (head.z - waist.z) * level + Math_SinS(phase) * radius, MTXMODE_NEW);
            Matrix_Mult(&play->billboardMtxF, MTXMODE_APPLY);
            Matrix_Scale(width, width * (1.6f + 0.65f * age), 1.0f, MTXMODE_APPLY);
            MtxF spriteMatrix;
            Matrix_Get(&spriteMatrix);
            Mtx* mtx = SkinMatrix_MtxFToNewMtx(gfxCtx, &spriteMatrix);
            if (mtx == NULL) {
                FrameInterpolation_RecordCloseChild();
                break;
            }

            gDPPipeSync(POLY_XLU_DISP++);
            gSPMatrix(POLY_XLU_DISP++, mtx, G_MTX_PUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, 54, 37, 80, alpha);
            gSPVertex(POLY_XLU_DISP++, (uintptr_t)hazeQuad, 4, 0);
            gSP2Triangles(POLY_XLU_DISP++, 0, 1, 2, 0, 0, 2, 3, 0);
            gSPPopMatrix(POLY_XLU_DISP++, G_MTX_MODELVIEW);
            FrameInterpolation_RecordCloseChild();
        }
    } else {
        // Each mote keeps its own interpolation history as other motes enter and fade.
        static const u8 sparkleSlots[8] = { 0 };
        const u32 frame = play->gameplayFrames;
        for (u32 i = 0; i < ARRAY_COUNT(sparkleSlots); ++i) {
            const u32 clock = frame + i * 8;
            const u32 phase = clock & 63;
            const f32 envelope = Math_SinS((s16)(phase * 0x200));
            const f32 pulse = envelope * envelope;
            const s16 angle = (s16)(frame * 0x1C0 + i * 0x2000);
            const f32 level = ((i * 3) % 8) * 0.19f - 0.65f + phase * 0.006f;
            const f32 radius = height * (0.31f + 0.07f * pulse);
            const f32 size = (height / 56.0f) * (0.045f + 0.075f * pulse);
            const u8 alpha = (u8)(240.0f * pulse);

            FrameInterpolation_RecordOpenChild(&sparkleSlots[i], clock / 64);
            Matrix_Translate(waist.x + (head.x - waist.x) * level + Math_CosS(angle) * radius,
                             waist.y + (head.y - waist.y) * level,
                             waist.z + (head.z - waist.z) * level + Math_SinS(angle) * radius, MTXMODE_NEW);
            Matrix_Mult(&play->billboardMtxF, MTXMODE_APPLY);
            Matrix_Scale(size, size, 1.0f, MTXMODE_APPLY);
            MtxF spriteMatrix;
            Matrix_Get(&spriteMatrix);
            Mtx* mtx = SkinMatrix_MtxFToNewMtx(gfxCtx, &spriteMatrix);
            if (mtx == NULL) {
                FrameInterpolation_RecordCloseChild();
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
            FrameInterpolation_RecordCloseChild();
        }
    }

    Matrix_Pop();
    setupTranslucent(gfxCtx);
    CLOSE_DISPS(gfxCtx);
}

#endif
