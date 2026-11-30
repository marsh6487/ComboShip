#pragma once

// Include after the host's engine and GBI declarations.
#include "DeathFlameStyle.h"
#include "EnemyDeathEffects.h"

#include <libultraship/bridge/consolevariablebridge.h>
#include <string.h>

enum {
    DEATH_FLAME_SUBUNITS = 16,
    DEATH_FLAME_BODY_VERTICES = 4,
    DEATH_FLAME_EMBERS = 3,
    DEATH_FLAME_EMBER_VERTICES = 5,
    DEATH_FLAME_VERTICES = DEATH_FLAME_BODY_VERTICES + DEATH_FLAME_EMBERS * DEATH_FLAME_EMBER_VERTICES,
};

static inline void DeathFlame_Setup(GraphicsContext* gfx) {
#ifdef DEATH_FLAME_HOST_MM
    Gfx_SetupDL25_Xlu(gfx);
#else
    Gfx_SetupDL_25Xlu(gfx);
#endif
}

static inline int DeathFlame_ArenaHasRoom(const TwoHeadGfxArena* arena, size_t bytes) {
    const uintptr_t head = (uintptr_t)arena->p;
    const uintptr_t tail = (uintptr_t)arena->d;
    return head && tail >= head && tail - head >= bytes;
}

static inline void DeathFlame_Quad(Vtx* vertices, float y, float width, float height, float lean, int mirror,
                                   uint8_t alpha) {
    for (int i = 0; i < 4; ++i) {
        const int top = i >= 2;
        const int right = i == 1 || i == 2;
        Vtx* v = &vertices[i];
        memset(v, 0, sizeof(*v));
        v->v.ob[0] = (s16)(DEATH_FLAME_SUBUNITS * ((right ? width : -width) + (top ? lean : 0.f)));
        v->v.ob[1] = (s16)(DEATH_FLAME_SUBUNITS * (y + (top ? height : 0.f)));
        v->v.tc[0] = right != mirror ? (DEATH_FLAME_WIDTH - 1) * 32 : 0;
        v->v.tc[1] = top ? 0 : (DEATH_FLAME_HEIGHT - 1) * 32;
        v->v.cn[3] = alpha;
    }
}

static inline void DeathFlame_Ember(Vtx* vertices, float x, float y, float drift, float size, Color_RGB8 color,
                                    uint8_t alpha) {
    static const float corners[DEATH_FLAME_EMBER_VERTICES][2] = {
        { 0.f, 0.f }, { -1.f, 0.f }, { 0.f, -1.6f }, { 1.f, 0.f }, { 0.f, 1.25f },
    };
    for (int i = 0; i < DEATH_FLAME_EMBER_VERTICES; ++i) {
        Vtx* v = &vertices[i];
        memset(v, 0, sizeof(*v));
        v->v.ob[0] = (s16)(DEATH_FLAME_SUBUNITS * (x + (corners[i][0] + drift * corners[i][1]) * size));
        v->v.ob[1] = (s16)(DEATH_FLAME_SUBUNITS * (y + corners[i][1] * size));
        v->v.ob[2] = DEATH_FLAME_SUBUNITS;
        v->v.cn[0] = color.r;
        v->v.cn[1] = color.g;
        v->v.cn[2] = color.b;
        v->v.cn[3] = i == 0 ? alpha : 0;
    }
}

static inline void DeathFlame_Palette(Color_RGBA8 primary, Color_RGB8 env, Color_RGB8* edge, Color_RGB8* core) {
    const float strongest = fmaxf(1.f, fmaxf(env.r, fmaxf(env.g, env.b)));
    const float red = env.r / strongest;
    const float green = env.g / strongest;
    const float blue = env.b / strongest;
    const float cool = fmaxf(blue - red, 0.f);
    *edge = (Color_RGB8){ DeathFlame_Byte(8.f + 224.f * red + 44.f * cool),
                          DeathFlame_Byte(13.f + 39.f * red + 157.f * green + 68.f * cool),
                          DeathFlame_Byte(6.f + 22.f * green + 225.f * blue) };
    *core = (Color_RGB8){ DeathFlame_Byte(91.f + .65f * primary.r - 45.f * cool),
                          DeathFlame_Byte(88.f + .66f * primary.g),
                          DeathFlame_Byte(88.f + .41f * primary.b + 58.f * cool) };
}

static inline Gfx* DeathFlame_LoadStamp(Gfx* command, const DeathFlameTexel* pixels) {
    // Use the physical IA16 row stride and the renderer's full-size block load.
    // The ordinary GBI macro truncates images larger than its 12-bit count.
    gDPSetTextureImage(command++, G_IM_FMT_IA, G_IM_SIZ_16b, DEATH_FLAME_WIDTH, pixels);
    gDPSetTile(command++, G_IM_FMT_IA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD,
               G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD);
    gDPLoadSync(command++);
    gDPLoadBlockWide(command, G_TX_LOADTILE, 0, 0, DEATH_FLAME_WIDTH * DEATH_FLAME_HEIGHT - 1,
                     CALC_DXT(DEATH_FLAME_WIDTH, G_IM_SIZ_16b_BYTES));
    command += 2;
    gDPPipeSync(command++);
    gDPSetTile(command++, G_IM_FMT_IA, G_IM_SIZ_16b, DEATH_FLAME_WIDTH * G_IM_SIZ_16b_BYTES / 8, 0,
               G_TX_RENDERTILE, 0, G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD, G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD);
    gDPSetTileSize(command++, G_TX_RENDERTILE, 0, 0, (DEATH_FLAME_WIDTH - 1) << G_TEXTURE_IMAGE_FRAC,
                   (DEATH_FLAME_HEIGHT - 1) << G_TEXTURE_IMAGE_FRAC);
    return command;
}

/* Return zero before emitting anything if native assets should draw instead. */
static inline int DeathFlame_DrawRemake(PlayState* play, Vec3f pos, u32 index, int life, int duration, float scale,
                                        Color_RGBA8 primary, Color_RGB8 environment) {
    static _Alignas(16) DeathFlameTexel stamps[DEATH_FLAME_FRAMES][DEATH_FLAME_HEIGHT][DEATH_FLAME_WIDTH];
    static uint16_t ready;
    if (!CVarGetInteger(DEATH_FLAME_REMAKE_CVAR, 0))
        return 0;
    if (!(scale > 0.f) || duration <= 0)
        return 0;

    typedef struct {
        Mtx model;
        Mtx restore;
        Vtx vertices[DEATH_FLAME_VERTICES];
    } FlameDraw;
    GraphicsContext* gfx = play->state.gfxCtx;
    if (!DeathFlame_ArenaHasRoom(&gfx->polyOpa, ((sizeof(FlameDraw) + 15) & ~(size_t)15) + 2 * sizeof(Gfx)) ||
        !DeathFlame_ArenaHasRoom(&gfx->polyXlu, 64 * sizeof(Gfx)) ||
        !DeathFlame_ArenaHasRoom(&gfx->overlay, 2 * sizeof(Gfx)))
        return 0;
#ifdef DEATH_FLAME_HOST_MM
    FlameDraw* frame = GRAPH_ALLOC(gfx, sizeof(FlameDraw));
#else
    FlameDraw* frame = Graph_Alloc(gfx, sizeof(FlameDraw));
#endif
    if (!frame)
        return 0;
    const float age = DeathFlame_Phase(life, duration);
    const float translucency = 1.f - primary.a * (1.f / 255.f);
    const float opacity = DeathFlame_Opacity(age) * primary.a * (1.f + .62f * translucency);
    const float variation = DeathFlame_Hash(index, 3);
    const int stamp = DeathFlame_StampIndex(age);
    if (!(ready & (1u << stamp))) {
        DeathFlame_Shape(stamps[stamp], stamp);
        ready |= 1u << stamp;
    }
    Color_RGB8 edge, core;
    DeathFlame_Palette(primary, environment, &edge, &core);
    DeathFlame_Quad(frame->vertices, -7.f + age * 15.f, 26.f + 2.f * variation,
                    46.f + 9.f * DeathFlame_Smooth(age * 4.f) + variation * 4.f, 5.f * (variation - .5f),
                    index & 1u, DeathFlame_Byte(opacity));

    for (int i = 0; i < DEATH_FLAME_EMBERS; ++i) {
        const float seed = DeathFlame_Hash(index, i + 7);
        const float direction = (i + index) & 1u ? -1.f : 1.f;
        const float time = DeathFlame_Clamp(age - (.06f + .06f * i) * seed, 0.f, 1.f);
        const float x = direction * (5.f + 6.f * seed + (12.f + 15.f * seed) * time * time);
        const float y = 14.f + 7.f * i + (31.f + 20.f * seed) * time;
        const float size = (.8f + .5f * seed) * (1.f - .45f * time);
        const float brightness = .79f * DeathFlame_Smooth(time * 8.f) * (1.f - .63f * time);
        DeathFlame_Ember(frame->vertices + DEATH_FLAME_BODY_VERTICES + DEATH_FLAME_EMBER_VERTICES * i, x, y,
                         .5f * direction, size, core, DeathFlame_Byte(opacity * brightness));
    }

    MtxF model = play->billboardMtxF;
    scale /= DEATH_FLAME_SUBUNITS;
    model.xx *= scale;
    model.xy *= scale;
    model.xz *= scale;
    model.yx *= scale;
    model.yy *= scale;
    model.yz *= scale;
    model.zx *= scale;
    model.zy *= scale;
    model.zz *= scale;
    model.xw = pos.x;
    model.yw = pos.y;
    model.zw = pos.z;
    MtxF restore;
    Matrix_Get(&restore);
    Matrix_MtxFToMtx(&model, &frame->model);
    Matrix_MtxFToMtx(&restore, &frame->restore);

    OPEN_DISPS(gfx);
    DeathFlame_Setup(gfx);
    gDPPipeSync(POLY_XLU_DISP++);
    gDPSetCycleType(POLY_XLU_DISP++, G_CYC_1CYCLE);
    gDPSetRenderMode(POLY_XLU_DISP++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_CULL_BOTH | G_FOG | G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(POLY_XLU_DISP++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);
    gDPSetTextureLUT(POLY_XLU_DISP++, G_TT_NONE);
    gDPSetTextureFilter(POLY_XLU_DISP++, G_TF_BILERP);
    gSPTexture(POLY_XLU_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gDPSetEnvColor(POLY_XLU_DISP++, edge.r, edge.g, edge.b, 255);
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, core.r, core.g, core.b, 255);
    // Intensity mixes the heat colors. Texture alpha cuts out the flame independently.
    gDPSetCombineLERP(POLY_XLU_DISP++, PRIMITIVE, ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, SHADE, 0,
                     PRIMITIVE, ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, SHADE, 0);
    POLY_XLU_DISP = DeathFlame_LoadStamp(POLY_XLU_DISP, &stamps[stamp][0][0]);
    gSPMatrix(POLY_XLU_DISP++, &frame->model, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPVertex(POLY_XLU_DISP++, (uintptr_t)frame->vertices, DEATH_FLAME_VERTICES, 0);
    gSP2Triangles(POLY_XLU_DISP++, 0, 1, 2, 0, 0, 2, 3, 0);
    gDPPipeSync(POLY_XLU_DISP++);
    gSPTexture(POLY_XLU_DISP++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCombineMode(POLY_XLU_DISP++, G_CC_SHADE, G_CC_SHADE);
    for (int i = DEATH_FLAME_BODY_VERTICES; i < DEATH_FLAME_VERTICES; i += DEATH_FLAME_EMBER_VERTICES) {
        gSP2Triangles(POLY_XLU_DISP++, i, i + 1, i + 2, 0, i, i + 2, i + 3, 0);
        gSP2Triangles(POLY_XLU_DISP++, i, i + 3, i + 4, 0, i, i + 4, i + 1, 0);
    }
    gSPMatrix(POLY_XLU_DISP++, &frame->restore, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    DeathFlame_Setup(gfx);
    CLOSE_DISPS(gfx);
    return 1;
}
