#include "banjo_rom.h"
#include "bk_sprite.h"

#define BANJO_FINALIZE_MATRIX(gfx) BANJO_EGG_FINALIZE_MATRIX(gfx)
#define BANJO_SETUP_OPA(gfx) BANJO_EGG_SETUP_OPA(gfx)
#define BANJO_ALLOC_GFX(gfx, size) BANJO_EGG_ALLOC_GFX(gfx, size)
#include "BanjoRender.inc"
#undef BANJO_ALLOC_GFX
#undef BANJO_SETUP_OPA
#undef BANJO_FINALIZE_MATRIX

enum {
    BANJO_BLUE_EGG = 0x708,
    BANJO_DARK_BLUE_SPARKLE = 0x711,
    BANJO_WHITE_SPARKLE = 0x716,
    BANJO_EGGSHELL = 0x360,
    BANJO_SPARKLE_TICKS = 9,
    BANJO_SHELL_TICKS = 90,
};
static const float sBanjoEggWorldScale = 0.4f;
static BkSprite sBanjoEggSprite;
static BkSprite sBanjoEggSparkles[2];
static BkModel sBanjoEggshellModel;
static BkMesh sBanjoEggshellMesh;

static unsigned BanjoEgg_UpdateRate(void) {
    return R_UPDATE_RATE > 0 ? R_UPDATE_RATE : 1;
}

static bool BanjoEgg_HasNativeSprite(void) {
    static bool attempted;
    if (!attempted && BanjoRom_Get() != NULL) {
        attempted = true;
        BkSprite_Load(&sBanjoEggSprite, BANJO_BLUE_EGG);
        BkSprite_Load(&sBanjoEggSparkles[0], BANJO_DARK_BLUE_SPARKLE);
        BkSprite_Load(&sBanjoEggSparkles[1], BANJO_WHITE_SPARKLE);
    }
    return sBanjoEggSprite.frameCount == 10;
}

static Vec3f BanjoEgg_VisualOrigin(const Actor* actor) {
    Vec3f origin = actor->world.pos;
    // The host's bomb grow-out only affects its own visuals.
    origin.y += actor->shape.yOffset * 0.01f;
    return origin;
}

static void BanjoEgg_DrawBillboard(PlayState* play, const BkSprite* sprite, const BkSpriteFrame* frame, Vec3f origin,
                                   float size, s16 roll, u8 alpha) {
    GraphicsContext* gfx = play->state.gfxCtx;
    const size_t vertexBytes = frame->chunkCount * 4 * sizeof(Vtx);
    if ((uintptr_t)gfx->polyOpa.d < (uintptr_t)gfx->polyOpa.p + ALIGN16(vertexBytes) + ALIGN16(sizeof(Mtx)) ||
        (uintptr_t)gfx->polyXlu.d < (uintptr_t)gfx->polyXlu.p + (24 + 12 * frame->chunkCount) * sizeof(Gfx)) {
        return;
    }
    Vtx* vertices = BANJO_EGG_ALLOC_GFX(gfx, vertexBytes);
    if (vertices == NULL) {
        return;
    }

    const float scale = sBanjoEggWorldScale * size / 16.0f;
    Matrix_Push();
    Matrix_Translate(origin.x, origin.y, origin.z, MTXMODE_NEW);
    Matrix_ReplaceRotation(&play->billboardMtxF);
    Matrix_RotateZYX(0, 0, roll, MTXMODE_APPLY);
    Matrix_Scale(scale / frame->width, scale / frame->height, scale, MTXMODE_APPLY);
    Mtx* matrix = BANJO_EGG_FINALIZE_MATRIX(gfx);
    Matrix_Pop();
    if (matrix == NULL) {
        return;
    }

    OPEN_DISPS(gfx);
    Gfx** dl = &POLY_XLU_DISP;
    BANJO_EGG_SETUP_XLU(gfx);
    // The host setup uses two cycles. These sprites load a single texture tile.
    gDPSetCycleType((*dl)++, G_CYC_1CYCLE);
    gDPSetRenderMode((*dl)++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
    gSPGrayscale((*dl)++, false);
    gSPMatrix((*dl)++, matrix, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPClearGeometryMode((*dl)++, G_CULL_BOTH | G_FOG | G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gDPSetTextureLUT((*dl)++, G_TT_NONE);
    gDPSetTexturePersp((*dl)++, G_TP_PERSP);
    gDPSetCombineMode((*dl)++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetPrimColor((*dl)++, 0, 0, 255, 255, 255, alpha);
    gSPTexture((*dl)++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);

    // Preserve the cropped blocks' positions around the original sprite origin.
    for (uint16_t i = 0; i < frame->chunkCount; i++, vertices += 4) {
        const BkSpriteChunk* chunk = &frame->chunks[i];
        for (unsigned corner = 0; corner < 4; corner++) {
            const bool right = (corner & 1) != 0;
            const bool bottom = (corner & 2) != 0;
            const int x = right ? chunk->width - 1 : 0;
            const int y = bottom ? chunk->height - 1 : 0;
            vertices[corner] =
                (Vtx){ .v = { .ob = { (chunk->x - frame->originX + x) * 16, (frame->originY - chunk->y - y) * 16, 0 },
                              .tc = { x * 32, y * 32 },
                              .cn = { 255, 255, 255, 255 } } };
        }
        // The decoded crop stores its rows tightly, even when the tile is padded in TMEM.
        if (sprite->bytesPerTexel == 2) {
            gDPLoadTextureTile((*dl)++, chunk->pixels, G_IM_FMT_RGBA, G_IM_SIZ_16b, chunk->width, chunk->height, 0, 0,
                               chunk->width - 1, chunk->height - 1, 0, G_TX_CLAMP, G_TX_CLAMP, G_TX_NOMASK,
                               G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
        } else {
            gDPLoadTextureTile((*dl)++, chunk->pixels, G_IM_FMT_RGBA, G_IM_SIZ_32b, chunk->width, chunk->height, 0, 0,
                               chunk->width - 1, chunk->height - 1, 0, G_TX_CLAMP, G_TX_CLAMP, G_TX_NOMASK,
                               G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
        }
        gSPVertex((*dl)++, (uintptr_t)vertices, 4, 0);
        gSP2Triangles((*dl)++, 0, 2, 1, 0, 1, 2, 3, 0);
    }
    BANJO_EGG_SETUP_XLU(gfx);
    CLOSE_DISPS(gfx);
}

static bool BanjoEgg_DrawNative(PlayState* play, const EnBom* egg) {
    if (!BanjoEgg_HasNativeSprite()) {
        return false;
    }
    const unsigned update = egg->banjoEggVisualTicks / 2; // Sprite frames follow BK's 30 Hz clock.
    const unsigned frame = 9 - update % 10;
    const bool forward = egg->banjoEggSpawnParam == BOMB_SPAWN_BANJO_FORWARD_EGG;
    const float size = fminf(50.0f, 20.0f + (forward ? 4.0f : 8.0f) * update);
    BanjoEgg_DrawBillboard(play, &sBanjoEggSprite, &sBanjoEggSprite.frames[frame], BanjoEgg_VisualOrigin(&egg->actor),
                           size, 0, 255);
    return true;
}

static void BanjoEgg_StepParticle(EffectSs* effect, float gravity) {
    const unsigned ticks = BanjoEgg_UpdateRate();
    const float seconds = ticks / 60.0f;
    effect->regs[0] += ticks;
    effect->pos.x += effect->vec.x * seconds;
    effect->pos.y += (effect->vec.y + gravity * seconds * 0.5f) * seconds;
    effect->pos.z += effect->vec.z * seconds;
    effect->vec.y += gravity * seconds;
}

static void BanjoEgg_UpdateNativeSparkle(PlayState* play, u32 index, EffectSs* effect) {
    (void)play;
    (void)index;
    BanjoEgg_StepParticle(effect, -600.0f * sBanjoEggWorldScale);
    if (effect->regs[0] >= BANJO_SPARKLE_TICKS) {
        effect->life = -1;
    }
}

static void BanjoEgg_DrawNativeSparkle(PlayState* play, u32 index, EffectSs* effect) {
    (void)index;
    const BkSprite* sprite = effect->gfx;
    const float progress = fminf(effect->regs[0] / (float)BANJO_SPARKLE_TICKS, 1.0f);
    const s16 roll = (s16)(effect->regs[0] * (4.0f * 65536.0f / 360.0f));
    BanjoEgg_DrawBillboard(play, sprite, &sprite->frames[0], effect->pos, 50.0f - 30.0f * progress, roll,
                           (u8)(255.0f - 235.0f * progress));
}

static float BanjoEgg_RandomRange(float min, float max) {
    // The optional visual effects must not advance the host's gameplay RNG.
    static uint32_t random = UINT32_C(0x70871116);
    random = random * UINT32_C(1664525) + UINT32_C(1013904223);
    return min + (max - min) * (random >> 8) * (1.0f / 16777216.0f);
}

static void BanjoEgg_SpawnNativeSparkle(PlayState* play, const Actor* egg) {
    BkSprite* sprite = &sBanjoEggSparkles[BanjoEgg_RandomRange(0.0f, 1.0f) < 0.5f ? 0 : 1];
    if (sprite->frameCount != 1) {
        return;
    }
    Vec3f origin = BanjoEgg_VisualOrigin(egg);
    origin.x += BanjoEgg_RandomRange(-8.0f, 8.0f) * sBanjoEggWorldScale;
    origin.y += BanjoEgg_RandomRange(-8.0f, 8.0f) * sBanjoEggWorldScale;
    origin.z += BanjoEgg_RandomRange(-8.0f, 8.0f) * sBanjoEggWorldScale;
    EffectSs effect = { .pos = origin,
                        .update = BanjoEgg_UpdateNativeSparkle,
                        .draw = BanjoEgg_DrawNativeSparkle,
                        .gfx = sprite,
                        .life = BANJO_SPARKLE_TICKS,
                        .priority = 128,
                        .flags = 1 };
    effect.vec.x = BanjoEgg_RandomRange(-100.0f, 100.0f) * sBanjoEggWorldScale;
    effect.vec.y = BanjoEgg_RandomRange(-100.0f, 100.0f) * sBanjoEggWorldScale;
    EffectSs_Insert(play, &effect);
}

static bool BanjoEgg_PrepareShell(void) {
    static bool attempted;
    if (!attempted && BanjoRom_Get() != NULL) {
        attempted = true;
        if (BkModel_Load(&sBanjoEggshellModel, BANJO_EGGSHELL)) {
            const int16_t selectors[BK_SELECTOR_COUNT] = { 0 };
            const BkBoneChannels channels[BK_BONE_MAX] = { 0 };
            BkMatrix bones[BK_BONE_MAX + 1];
            BkModel_ComputeBoneMatrices(&sBanjoEggshellModel, channels, bones);
            BkMesh_Build(&sBanjoEggshellMesh, &sBanjoEggshellModel, bones, selectors);
        }
    }
    return sBanjoEggshellMesh.triangleCount != 0;
}

static void BanjoEgg_UpdateShell(PlayState* play, u32 index, EffectSs* effect) {
    (void)play;
    (void)index;
    BanjoEgg_StepParticle(effect, -800.0f * sBanjoEggWorldScale);
    if (effect->regs[0] >= BANJO_SHELL_TICKS) {
        effect->life = -1;
    }
}

static void BanjoEgg_DrawShell(PlayState* play, u32 index, EffectSs* effect) {
    (void)index;
    const float age = effect->regs[0] / 60.0f;
    const BanjoPlacement placement = {
        .position = effect->pos,
        .pitchYawRoll = { age * effect->regs[1], age * effect->regs[2], age * effect->regs[3] },
        .scale = sBanjoEggWorldScale * effect->regs[4] * 0.001f,
    };
    BanjoRender_DrawMesh(play, &sBanjoEggshellMesh, &sBanjoEggshellModel, &placement);
}

static bool BanjoEgg_Shatter(PlayState* play, const Actor* egg) {
    if (!BanjoEgg_HasNativeSprite() || !BanjoEgg_PrepareShell()) {
        return false;
    }
    const Vec3f origin = BanjoEgg_VisualOrigin(egg);
    for (unsigned i = 0; i < 5; i++) {
        EffectSs effect = { .pos = origin,
                            .update = BanjoEgg_UpdateShell,
                            .draw = BanjoEgg_DrawShell,
                            .life = BANJO_SHELL_TICKS,
                            .priority = 128,
                            .flags = 1 };
        effect.pos.x += BanjoEgg_RandomRange(-10.0f, 10.0f) * sBanjoEggWorldScale;
        effect.pos.y += BanjoEgg_RandomRange(-10.0f, 10.0f) * sBanjoEggWorldScale;
        effect.pos.z += BanjoEgg_RandomRange(-10.0f, 10.0f) * sBanjoEggWorldScale;
        effect.vec.x = BanjoEgg_RandomRange(-200.0f, 200.0f) * sBanjoEggWorldScale;
        effect.vec.y = BanjoEgg_RandomRange(200.0f, 400.0f) * sBanjoEggWorldScale;
        effect.vec.z = BanjoEgg_RandomRange(-200.0f, 200.0f) * sBanjoEggWorldScale;
        effect.regs[1] = BanjoEgg_RandomRange(400.0f, 800.0f);
        effect.regs[2] = BanjoEgg_RandomRange(400.0f, 800.0f);
        effect.regs[3] = BanjoEgg_RandomRange(400.0f, 800.0f);
        effect.regs[4] = BanjoEgg_RandomRange(800.0f, 1000.0f);
        EffectSs_Insert(play, &effect);
    }
    return true;
}
