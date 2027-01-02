#pragma once

// Authored waterfall geometry and impact recipe. Include after global.h in the
// two Zora actor translation units; no actor state, save data or collision changes.
#include "render/FieldSurfaceHost.h"
#include "objects/object_spot07_object/object_spot07_object.h"
#include <math.h>
#include <stdint.h>
#include "mods/zora_cascade_bounds.h"
#include "mods/scene_water.h"

typedef struct {
    float x, top, base, back, front, crestWidth, footWidth;
} ZoraCascadeProfile;

#define ZORA_CASCADE_LANES 24
#define ZORA_CASCADE_ROWS 20
#define ZORA_IMPACT_BED_ROWS 8
#define ZORA_IMPACT_BED_COLUMNS 17
#define ZORA_IMPACT_SHEETS 12
#define ZORA_IMPACT_DROPS 32
#define ZORA_IMPACT_ROWS 5
#define ZORA_IMPACT_LANES 5
#define ZORA_IMPACT_VERTICES                                                                                      \
    (ZORA_IMPACT_BED_ROWS * ZORA_IMPACT_BED_COLUMNS + ZORA_IMPACT_SHEETS * ZORA_IMPACT_ROWS * ZORA_IMPACT_LANES + \
     ZORA_IMPACT_DROPS * 10)

static inline float ZoraCascade_Clamp(float v, float lo, float hi) {
    return fminf(hi, fmaxf(lo, v));
}

static inline float ZoraCascade_Seed(unsigned index, unsigned lane) {
    uint32_t value = (index + 1u) * 0x9e3779b9u ^ (lane + 1u) * 0x85ebca6bu;
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    return (value & 0xffffu) / 65535.f;
}

static inline void ZoraCascade_Vertex(Vtx* vertex, float x, float y, float z, float u, float v, float shade,
                                      float alpha) {
    *vertex = (Vtx){ 0 };
    vertex->v.ob[0] = (s32)roundf(x);
    vertex->v.ob[1] = (s32)roundf(y);
    vertex->v.ob[2] = (s32)roundf(z);
    vertex->v.tc[0] = (s16)roundf(u * 1024.f);
    vertex->v.tc[1] = (s16)roundf(v * 4096.f);
    vertex->v.cn[0] = vertex->v.cn[1] = vertex->v.cn[2] = (u8)roundf(255.f * ZoraCascade_Clamp(shade, 0.f, 1.f));
    vertex->v.cn[3] = (u8)roundf(255.f * ZoraCascade_Clamp(alpha, 0.f, 1.f));
}

// R15 reviewed folds, gathered crest, long flow paths and flared toe. Actor-local
// anchors are the two approved tall/low profiles. Tessellation is bounded.
static inline ZoraCascadeProfile ZoraCascade_DomainProfile(int lower) {
    return lower ? (ZoraCascadeProfile){ -6411.f, -1261.f, -2161.f, 7367.f, 8301.f, 1600.f, 1744.f }
                 : (ZoraCascadeProfile){ -1963.f, 8820.f, 0.f, -10056.f, -8834.f, 1600.f, 2400.f };
}

static inline void ZoraCascade_MakeSheet(const ZoraCascadeProfile* p, Vtx* vertices, float seconds) {
    static const float rows[ZORA_CASCADE_ROWS] = { 0,    .002f, .008f, .018f, .034f, .055f, .085f, .12f, .16f, .21f,
                                                   .27f, .34f,  .42f,  .51f,  .61f,  .72f,  .82f,  .90f, .96f, 1.f };
    const float height = p->top - p->base, span = p->front - p->back;
    // Fit the short spill and tall drop independently. Keep the dark
    // texture borders at the banks instead of tiling through the middle.
    const float repeats = ZoraCascade_Clamp(height / (4.f * p->crestWidth), .39f, 1.75f);
    // The actor scale is 0.1. Advance both sheets at 74 world units/s
    // regardless of height, leaving the independent spray clock alone.
    const float scroll = fmodf(seconds * (740.f * repeats / height), 1.f);
    for (int i = 0; i <= ZORA_CASCADE_LANES; ++i) {
        const float q = (float)i / ZORA_CASCADE_LANES, s = q * 2.f - 1.f;
        const float edge = ZoraCascade_Clamp((1.f - fabsf(s)) * 6.f, 0.f, 1.f);
        const float ridge = (sinf(q * 31.f + .3f) * .52f + cosf(q * 67.f + .8f) * .28f + sinf(q * 117.f) * .20f) * edge;
        const float bend = (sinf(q * 14.f + 1.1f) * .55f + cosf(q * 49.f) * .45f) * edge;
        const float channel = ZoraCascade_Clamp(.49f + .52f * ridge + .24f * bend, .06f, .94f);
        for (int j = 0; j < ZORA_CASCADE_ROWS; ++j) {
            const float t = rows[j], arc = fmaxf(0.f, sinf(3.14159265f * t));
            const float travel = (1.f - expf(-2.6f * sqrtf(t))) / (1.f - expf(-2.6f));
            const float width = p->crestWidth + (p->footWidth - p->crestWidth) * powf(t, .77f);
            const float x = p->x + s * width * .5f + p->crestWidth * .022f * bend * arc;
            const float y = p->top - height * t + fminf(p->crestWidth * .05f, height * .025f) * ridge * arc;
            const float z =
                p->back + span * travel +
                fminf(height * .06f, fminf(span * .32f, p->crestWidth * .17f)) * ridge * powf(arc, .7f) +
                fminf(height * .04f, fminf(span * .17f, p->crestWidth * .13f)) * bend * t * t * t * (1.f - t) * 4.f;
            const float aeration =
                ZoraCascade_Clamp(.14f + .70f * powf(t, .46f) + .30f * channel + .12f * ridge, 0.f, 1.f);
            // Taper the last strip into the animated bed. A nonzero final
            // alpha cuts a ruler-straight line across the refracted pool.
            const float alpha = j == ZORA_CASCADE_ROWS - 1 ? 0.f : (.57f + .28f * channel + .08f * t) * edge;
            // Shade is the retained texture fraction: white aerated toe, tinted liquid channels.
            ZoraCascade_Vertex(&vertices[j * (ZORA_CASCADE_LANES + 1) + i], x, y, z, .10f + q * .80f + .006f * ridge,
                               (p->top - y) * repeats / height + .0015f * bend * t - scroll, 1.f - aeration * .57f,
                               alpha);
        }
    }
}

typedef struct {
    float x, y, z, width, drop, scale, alongX, alongZ, forwardX, forwardZ;
} ZoraCascadeImpact;

static inline ZoraCascadeImpact ZoraCascade_Impact(const ZoraCascadeBounds* b) {
    ZoraCascadeImpact i = { 0 };
    const float xSpan = b->lowMax[0] - b->lowMin[0], zSpan = b->lowMax[2] - b->lowMin[2];
    i.x = (b->lowMin[0] + b->lowMax[0]) * .5f;
    i.y = b->min[1] + 3.f;
    i.z = (b->lowMin[2] + b->lowMax[2]) * .5f;
    i.width = fmaxf(xSpan, zSpan);
    i.drop = b->max[1] - b->min[1];
    i.scale = fminf(i.width * .20f, fmaxf(i.drop * .11f, i.width * .09f));
    i.alongX = xSpan >= zSpan ? 1.f : 0.f;
    i.alongZ = 1.f - i.alongX;
    const float highX = (b->highMin[0] + b->highMax[0]) * .5f;
    const float highZ = (b->highMin[2] + b->highMax[2]) * .5f;
    i.forwardX = i.alongZ * (i.x < highX ? -1.f : 1.f);
    i.forwardZ = i.alongX * (i.z < highZ ? -1.f : 1.f);
    return i;
}

static inline void ZoraCascade_ImpactVertex(Vtx* v, const ZoraCascadeImpact* i, float a, float h, float f, float u,
                                            float t, float shade, float alpha) {
    ZoraCascade_Vertex(v, i->x + i->alongX * a + i->forwardX * f, i->y + h, i->z + i->alongZ * a + i->forwardZ * f, u,
                       t, shade, alpha);
}

// R18 breaking sheets and gravity-driven drops: independently phased, bounded
// emitters. A fully open entrance has no main emitter; the side emitter is independent.
static inline void ZoraCascade_MakeImpact(const ZoraCascadeImpact* i, Vtx* vertices, float seconds, float strength,
                                          unsigned seed) {
    // The outgoing wash fades into the pool; waves are irregular and broken,
    // with a low foam crest at the landing line rather than a hard rectangle.
    for (int row = 0; row < ZORA_IMPACT_BED_ROWS; ++row) {
        const float t = (float)row / (ZORA_IMPACT_BED_ROWS - 1);
        for (int lane = 0; lane < ZORA_IMPACT_BED_COLUMNS; ++lane) {
            const float u = 2.f * lane / (ZORA_IMPACT_BED_COLUMNS - 1) - 1.f;
            const float edge = fminf(1.f, 4.f * (1.f - u * u));
            const float phase = t * 9.f - seconds * 2.5f + sinf(u * 8.f) * .8f;
            const float crest = powf(fmaxf(0.f, sinf(phase)), 5.f);
            const float coverage = edge * fminf(t * 7.f, 1.f) * (1.f - t) * (.41f + crest * .49f);
            const float a = u * (i->width * .52f + i->scale * .3f * t);
            const float f = i->scale * (-.26f + 1.95f * t + .07f * sinf(u * 18.f));
            ZoraCascade_ImpactVertex(vertices++, i, a, i->scale * .055f * crest * coverage, f,
                                     (u + 1.f) * 4.25f + .27f * t,
                                     t * .47f - fmodf(seconds * .06f, .5f) + .083f * sinf(11.f * u + t * 3.f),
                                     .25f + .4f * t, strength * coverage * .76f);
        }
    }
    for (int j = 0; j < ZORA_IMPACT_SHEETS; ++j) {
        const unsigned id = seed + j;
        const float r = ZoraCascade_Seed(id, 1), p = .55f + .55f * r;
        const float q = fmodf(seconds / p + ZoraCascade_Seed(id, 2), 1.f);
        const float amp = powf(fmaxf(0.f, sinf(3.14159265f * q)), 1.6f);
        const float center = (ZoraCascade_Seed(id, 0) - .5f) * i->width * .97f;
        // A rounded spray fan with transparent sides, foot and crest. Folding
        // a bright strip back onto itself exposed a hard polygon at its apex.
        const float skew = ZoraCascade_Seed(id, 6) - .5f;
        for (int row = 0; row < ZORA_IMPACT_ROWS; ++row) {
            const float t = (float)row / (ZORA_IMPACT_ROWS - 1);
            for (int lane = 0; lane < ZORA_IMPACT_LANES; ++lane) {
                const float u = 2.f * lane / (ZORA_IMPACT_LANES - 1) - 1.f;
                const float a = center + i->scale * (u * (.17f + .18f * r) * (1.f + .45f * t) + .24f * skew * t);
                const float h = i->scale * (.42f + .68f * r) * amp * t * (1.f - .46f * u * u + .28f * skew * u);
                const float f = i->scale * (.04f + .42f * q + t * t * (.31f + .40f * skew));
                const float alpha =
                    strength * (.43f + .33f * r) * amp * (1.f - u * u) * 6.f * t * (1.f - t) * (1.f - t);
                ZoraCascade_ImpactVertex(vertices++, i, a, h, f, (u + 1.f) * .5f + r, t * .38f - q * .32f, .20f, alpha);
            }
        }
    }
    for (int j = 0; j < ZORA_IMPACT_DROPS; ++j) {
        const unsigned id = seed + 100u + j;
        const float r = ZoraCascade_Seed(id, 0), p = .48f + .57f * ZoraCascade_Seed(id, 1);
        const float q = fmodf(seconds / p + ZoraCascade_Seed(id, 2), 1.f);
        const float life = .68f + .20f * ZoraCascade_Seed(id, 3), age = q / life;
        const float h = i->scale * (.7f + .8f * r) * 4.f * age * (1.f - age);
        const float a = (ZoraCascade_Seed(id, 4) - .5f) * i->width * .96f + (r - .5f) * i->scale * age;
        const float f = i->scale * (.10f + .86f * age * ZoraCascade_Seed(id, 5));
        const float alpha = age < 1.f ? strength * .64f * ZoraCascade_Clamp(age * 18.f, 0.f, 1.f) *
                                            ZoraCascade_Clamp((1.f - age) * 6.f, 0.f, 1.f)
                                      : 0.f;
        const float radius = i->scale * (.018f + .028f * r);
        // Two intersecting soft drops. Only the central vertex carries alpha.
        // Keep the perimeter at zero even over a bright pool or a lit wall.
        for (int axis = 0; axis < 2; ++axis) {
            const float dx = axis ? 0.f : radius;
            const float dz = axis ? radius : 0.f;
            const float y = fmaxf(0.f, h);
            const float v = .25f * r;
            ZoraCascade_ImpactVertex(vertices++, i, a, y, f, r, v, .12f, alpha);
            ZoraCascade_ImpactVertex(vertices++, i, a - dx, y, f - dz, r - .03f, v, .12f, 0.f);
            ZoraCascade_ImpactVertex(vertices++, i, a, y + radius * 2.f, f, r, v - .015f, .12f, 0.f);
            ZoraCascade_ImpactVertex(vertices++, i, a + dx, y, f + dz, r + .03f, v, .12f, 0.f);
            ZoraCascade_ImpactVertex(vertices++, i, a, fmaxf(0.f, y - radius * 2.f), f, r, v + .015f, .12f, 0.f);
        }
    }
}

static inline void ZoraCascade_DrawGrid(Gfx** cursor, Vtx* vertices, int rows, int columns) {
    for (int row = 0; row < rows - 1; ++row) {
        for (int first = 0; first < columns - 1; first += 15) {
            const int count = columns - first < 16 ? columns - first : 16;
            gSPVertex((*cursor)++, (uintptr_t)(vertices + row * columns + first), count, 0);
            gSPVertex((*cursor)++, (uintptr_t)(vertices + (row + 1) * columns + first), count, count);
            for (int j = 0; j < count - 1; ++j) {
                gSP2Triangles((*cursor)++, j, j + 1, count + j, 0, j + 1, count + j + 1, count + j, 0);
            }
        }
    }
}

static inline void ZoraCascade_Material(PlayState* play, Gfx** cursor, const void* texture, int foam) {
    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
    gDPPipeSync((*cursor)++);
    gSPClearGeometryMode((*cursor)++, G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gDPSetCycleType((*cursor)++, G_CYC_1CYCLE);
    gDPSetRenderMode((*cursor)++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
    gDPSetEnvColor((*cursor)++, 228, 246, 247, 255);
    if (foam) {
        // Modulate the IA texture mask by the animated vertex envelope.
        gDPSetCombineLERP((*cursor)++, TEXEL0, ENVIRONMENT, SHADE, ENVIRONMENT, TEXEL0, 0, SHADE, 0, TEXEL0,
                          ENVIRONMENT, SHADE, ENVIRONMENT, TEXEL0, 0, SHADE, 0);
    } else {
        gDPSetCombineLERP((*cursor)++, TEXEL0, ENVIRONMENT, SHADE, ENVIRONMENT, 0, 0, 0, SHADE, TEXEL0, ENVIRONMENT,
                          SHADE, ENVIRONMENT, 0, 0, 0, SHADE);
    }
    gSPTexture((*cursor)++, 0xffff, 0xffff, 0, G_TX_RENDERTILE, G_ON);
    gDPSetTextureFilter((*cursor)++, G_TF_BILERP);
    // Both original actor resources occupy 0x800 bytes. The existing authored
    // Alt texture is resolved by Fast3D with its full replacement dimensions.
    if (foam) {
        gDPLoadTextureBlock_4b((*cursor)++, texture, G_IM_FMT_IA, 64, 64, 0, G_TX_WRAP, G_TX_WRAP, 6, 6, 0, 0);
    } else {
        gDPLoadTextureBlock_4b((*cursor)++, texture, G_IM_FMT_IA, 32, 128, 0, G_TX_WRAP, G_TX_WRAP, 5, 7, 0, 0);
    }
}

static inline void ZoraCascade_DrawImpact(PlayState* play, const ZoraCascadeImpact* i, float strength, unsigned seed) {
    if (strength <= 0.f || i->width < 10.f || i->width > 24000.f || i->scale < 1.f)
        return;
    Vtx* v = Graph_Alloc(play->state.gfxCtx, ZORA_IMPACT_VERTICES * sizeof(Vtx));
    if (!v)
        return;
    const float seconds = play->gameplayFrames * .05f;
    ZoraCascade_MakeImpact(i, v, seconds, strength, seed);
    Gfx** cursor = &play->state.gfxCtx->polyXlu.p;
    // The generated wash already animates. A second framebuffer pass
    // cannot recover the texture mask and lights up transparent triangles.
    ZoraCascade_Material(play, cursor, object_spot07_object_Tex_004130, 1);
    ZoraCascade_DrawGrid(cursor, v, ZORA_IMPACT_BED_ROWS, ZORA_IMPACT_BED_COLUMNS);
    v += ZORA_IMPACT_BED_ROWS * ZORA_IMPACT_BED_COLUMNS;
    for (int sheet = 0; sheet < ZORA_IMPACT_SHEETS; ++sheet) {
        ZoraCascade_DrawGrid(cursor, v, ZORA_IMPACT_ROWS, ZORA_IMPACT_LANES);
        v += ZORA_IMPACT_ROWS * ZORA_IMPACT_LANES;
    }
    for (int j = 0; j < ZORA_IMPACT_DROPS; ++j) {
        gSPVertex((*cursor)++, (uintptr_t)v, 10, 0);
        for (int k = 0; k < 10; k += 5) {
            gSP2Triangles((*cursor)++, k, k + 1, k + 2, 0, k, k + 2, k + 3, 0);
            gSP2Triangles((*cursor)++, k, k + 3, k + 4, 0, k, k + 4, k + 1, 0);
        }
        v += 10;
    }
    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
}

static inline int ZoraCascade_DrawDomain(PlayState* play, int lower) {
    if (lower != 0 && lower != 1)
        return 0;
    if (!CVarGetInteger(FIELD_SURFACE_FALL_CVAR, 0) || SeasonScene_IsWaterScrollFrozen(play) ||
        gSaveContext.gameMode != GAMEMODE_NORMAL)
        return 0;
    const ZoraCascadeProfile p = ZoraCascade_DomainProfile(lower);
    Vtx* v = Graph_Alloc(play->state.gfxCtx, ZORA_CASCADE_ROWS * (ZORA_CASCADE_LANES + 1) * sizeof(Vtx));
    if (!v)
        return 0;
    // Commit the replacement only after allocation succeeds. The fallback
    // caller draws the complete original list if we return zero.
    SceneWater_DrawDomainPool(play, lower ? object_spot07_object_DL_000BE0 : object_spot07_object_DL_000460);
    ZoraCascade_MakeSheet(&p, v, play->gameplayFrames * .05f);
    Gfx** cursor = &play->state.gfxCtx->polyXlu.p;
    const int material =
        FieldSurface_BeginActor(cursor, FIELD_SURFACE_FALL,
                                play->envCtx.lightSettings.ambientColor[1] + play->envCtx.lightSettings.light1Color[1],
                                play->gameplayFrames, play->pauseCtx.state || play->pauseCtx.debugState);
    if (material)
        gSPFieldGrass((*cursor)++, FIELD_SURFACE_POLICY, FIELD_DOMAIN_CURTAIN, 0);
    ZoraCascade_Material(play, cursor, object_spot07_object_Tex_004930, 0);
    ZoraCascade_DrawGrid(cursor, v, ZORA_CASCADE_ROWS, ZORA_CASCADE_LANES + 1);
    FieldSurface_EndActor(cursor, material);
    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
    const ZoraCascadeImpact impact = { p.x,
                                       p.base + 3.f,
                                       p.front,
                                       p.footWidth,
                                       p.top - p.base,
                                       fminf(p.footWidth * .20f, fmaxf((p.top - p.base) * .11f, p.footWidth * .09f)),
                                       1.f,
                                       0.f,
                                       0.f,
                                       1.f };
    ZoraCascade_DrawImpact(play, &impact, 1.f, lower ? 38u : 21u);
    return 1;
}
