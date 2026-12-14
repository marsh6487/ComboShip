#ifndef COMBO_SHADOW_PLAYER_SHIMMER_H
#define COMBO_SHADOW_PLAYER_SHIMMER_H

static void ShadowPlayer_DrawShimmer(PlayState* play, Player* player, void (*setupTranslucent)(GraphicsContext*)) {
    Vec3f* waist = &player->bodyPartsPos[PLAYER_BODYPART_WAIST];
    Vec3f* head = &player->bodyPartsPos[PLAYER_BODYPART_HEAD];
    f32 torsoSize = Math_Vec3f_DistXYZ(waist, head);
    if (torsoSize < 0.01f) {
        return;
    }

    GraphicsContext* gfxCtx = play->state.gfxCtx;
    OPEN_DISPS(gfxCtx);
    setupTranslucent(gfxCtx);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_FOG | G_LIGHTING);
    Matrix_Push();

    // Use the Fierce Deity sparkle display list and the native sparkle's
    // grow-then-shrink pulse. Evaluate it from game time and the animated pose.
    const u32 frame = play->gameplayFrames;
    for (u32 i = 0; i < 5; ++i) {
        u32 phase = (frame + i * 13) & 63;
        f32 pulse = Math_SinS((s16)(phase * 0x200));
        s16 angle = (s16)(frame * 0x1C0 + i * 0x3333);
        f32 level = ((i * 3) % 5) * 0.28f - 0.50f + phase * 0.004f;
        f32 radius = torsoSize * (0.64f + 0.08f * pulse);
        f32 size = (torsoSize / 28.0f) * (0.022f + 0.038f * pulse);
        s32 dark = i & 1;
        u8 alpha = (u8)(180.0f * pulse);

        Matrix_Translate(waist->x + (head->x - waist->x) * level + Math_CosS(angle) * radius,
                         waist->y + (head->y - waist->y) * level,
                         waist->z + (head->z - waist->z) * level + Math_SinS(angle) * radius, MTXMODE_NEW);
        Matrix_Mult(&play->billboardMtxF, MTXMODE_APPLY);
        Matrix_Scale(size, size, 1.0f, MTXMODE_APPLY);
        MtxF spriteMatrix;
        Matrix_Get(&spriteMatrix);
        Mtx* mtx = SkinMatrix_MtxFToNewMtx(gfxCtx, &spriteMatrix);
        if (mtx == NULL) {
            break;
        }

        gSPMatrix(POLY_XLU_DISP++, mtx, G_MTX_PUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gDPSetPrimColor(POLY_XLU_DISP++, 0x80, 0x80, dark ? 12 : 255, dark ? 0 : 38, dark ? 4 : 57, alpha);
        gDPSetEnvColor(POLY_XLU_DISP++, dark ? 162 : 12, dark ? 13 : 0, dark ? 35 : 4, 0);
        gSPDisplayList(POLY_XLU_DISP++, gEffSparklesDL);
        gSPPopMatrix(POLY_XLU_DISP++, G_MTX_MODELVIEW);
    }

    Matrix_Pop();
    setupTranslucent(gfxCtx);
    CLOSE_DISPS(gfxCtx);
}

#endif
