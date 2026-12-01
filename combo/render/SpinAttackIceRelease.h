// Native Ice release shared by OoT and MM. Geometry and IA8 masks are immutable.
#ifndef COMBO_SPIN_ATTACK_ICE_RELEASE_H
#define COMBO_SPIN_ATTACK_ICE_RELEASE_H

#include "align_asset_macro.h"
#include "soh/frame_interpolation.h"
#include <stdlib.h>

enum { CW_ICE_SOLID = 3, CW_ICE_BLADES = 2, CW_ICE_FIRST_FLECK = 3, CW_ICE_MATERIAL_WORDS = 16 };

typedef struct {
    uint16_t first;
    uint8_t count, lanes, material, model, glint;
    int16_t center[3];
} CwIceStrip;

typedef struct {
    float angle, radius, height, rise;
} CwIceFleck;

typedef struct {
    const Vtx* vertices;
    const CwIceStrip* strips;
    const CwIceFleck* flecks;
    int vertexCount, dynamicStart, stripCount, fleckCount, triangleCount;
} CwIceMesh;

#define CW_ICE_VERTEX(x, y, z, u, v, light, alpha) \
    {                                              \
        {                                          \
            { x, y, z }, 0, { u, v }, {            \
                light, light, light, alpha         \
            }                                      \
        }                                          \
    }
#include "ice_spin/geometry.inc"
#undef CW_ICE_VERTEX
#include "ice_spin/textures.inc"

enum {
    CW_ICE_MAX_MODELS = CW_ICE_FIRST_FLECK + sizeof(sIceGreatFlecks) / sizeof(*sIceGreatFlecks),
    CW_ICE_MAX_STRIPS = sizeof(sIceGreatStrips) / sizeof(*sIceGreatStrips),
};

typedef struct {
    Mtx matrices[CW_ICE_MAX_MODELS];
    Gfx materials[4][CW_ICE_MATERIAL_WORDS];
} CwIceFrame;

static inline void CwIceRelease_Material(Gfx* dl, int material, float phase, float phaseStep) {
    gDPPipeSync(dl++);
    // Cycle one computes a neutral intensity and opacity. Cycle two maps intensity
    // onto the editor's RGB endpoints and multiplies opacity by the actor fade.
#define CW_ICE_PALETTE PRIMITIVE, ENVIRONMENT, COMBINED, ENVIRONMENT, COMBINED, 0, PRIMITIVE, 0
    if (material == CW_ICE_SOLID) {
        gSPTexture(dl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
        gDPSetCombineMode(dl++, G_CC_SHADE, CW_ICE_PALETTE);
    } else {
        static const float rates[] = { .053f, .030f, .010f };
        float rate = rates[material] * (128 * 4);
        // Fast3D subtracts the tile origin. Keep the two endpoints on the same
        // side of the wrap so the short forward sweep survives replay.
        float end = -fmodf(phase * rate, 512.f);
        float start = end + phaseStep * rate;
        gSPTexture(dl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
        gDPSetCombineMode(dl++, G_CC_MODULATEIA, CW_ICE_PALETTE);
        gDPLoadTextureBlock(dl++, sIceTextures[material], G_IM_FMT_IA, G_IM_SIZ_8b, 128, 32, 0, G_TX_WRAP, G_TX_CLAMP,
                            7, 5, G_TX_NOLOD, G_TX_NOLOD);
        gDPSetTileSizeLerp(dl, G_TX_RENDERTILE, start, 0, start + 508, 124, end, 0, end + 508, 124);
        dl += 5;
    }
#undef CW_ICE_PALETTE
    gSPEndDisplayList(dl);
}

// Compose the yaw and local translation with the native spin actor's model.
static inline void CwIceRelease_Model(MtxF* out, const MtxF* parent, float angle, float radius, float height) {
    float c = cosf(angle), s = sinf(angle);
    for (int i = 0; i < 4; ++i) {
        out->mf[0][i] = parent->mf[0][i] * c + parent->mf[2][i] * s;
        out->mf[1][i] = parent->mf[1][i];
        out->mf[2][i] = parent->mf[2][i] * c - parent->mf[0][i] * s;
        out->mf[3][i] = parent->mf[3][i] + out->mf[0][i] * radius + parent->mf[1][i] * height;
    }
}

typedef struct {
    float depth;
    int index;
} CwIceSortEntry;

static inline int CwIceRelease_BackToFront(const void* a, const void* b) {
    const CwIceSortEntry* first = (const CwIceSortEntry*)a;
    const CwIceSortEntry* second = (const CwIceSortEntry*)b;
    if (first->depth != second->depth)
        return first->depth < second->depth ? 1 : -1;
    return first->index - second->index;
}

static inline int CwIceRelease_HasRoom(uintptr_t head, uintptr_t tail, size_t bytes) {
    return tail >= head && tail - head >= bytes;
}

static inline int CwSpinDraw_IceRelease(PlayState* play, int great, float phase, float alpha, unsigned primary,
                                        unsigned environment) {
    if (!isfinite(alpha) || !isfinite(phase))
        return 0;
    if (alpha <= 0.f)
        return 1;
    alpha = fminf(1.f, alpha);
    const CwIceMesh* mesh = great ? &sIceGreat : &sIceRegular;
    size_t dynamicBytes = (mesh->vertexCount - mesh->dynamicStart) * sizeof(Vtx);
    size_t bytes = sizeof(CwIceFrame) + dynamicBytes;
    // At most one matrix, material call and vertex load per strip. Each triangle pair uses one word.
    size_t commands = mesh->stripCount * 3 + mesh->triangleCount / 2 + 24;
    GraphicsContext* gfx = play->state.gfxCtx;
    if (!CwIceRelease_HasRoom((uintptr_t)gfx->polyOpa.p, (uintptr_t)gfx->polyOpa.d & ~(uintptr_t)15,
                              ((bytes + 15) & ~(size_t)15) + 2 * sizeof(Gfx)) ||
        !CwIceRelease_HasRoom((uintptr_t)gfx->polyXlu.p, (uintptr_t)gfx->polyXlu.d, commands * sizeof(Gfx)) ||
        !CwIceRelease_HasRoom((uintptr_t)gfx->overlay.p, (uintptr_t)gfx->overlay.d, 2 * sizeof(Gfx)))
        return 0;
    CwIceFrame* frame = (CwIceFrame*)CwSpinDraw_Alloc(gfx, bytes);
    if (!frame)
        return 0;
    Vtx* animated = (Vtx*)(frame + 1);
    memcpy(animated, mesh->vertices + mesh->dynamicStart, dynamicBytes);

    MtxF parent;
    Matrix_Get(&parent);
    Vec3f forward = { -play->billboardMtxF.xz, -play->billboardMtxF.yz, -play->billboardMtxF.zz };
    float depth[CW_ICE_MAX_MODELS][4];
    float spin = -.106f * phase;
    float flight = .92f * (1.f - alpha);
    // Record in stable part order. Only submission order changes as the camera moves.
    FrameInterpolation_RecordOpenChild(mesh, 0);
    for (int i = 0; i < CW_ICE_FIRST_FLECK + mesh->fleckCount; ++i) {
        float angle = 0, radius = 0, height = 0;
        if (i == 1)
            angle = -.084f * phase;
        else if (i == CW_ICE_BLADES)
            angle = spin;
        else if (i >= CW_ICE_FIRST_FLECK) {
            const CwIceFleck* f = &mesh->flecks[i - CW_ICE_FIRST_FLECK];
            angle = spin + f->angle - .45f * flight;
            radius = 480.f * (f->radius + .67f * flight);
            height = 480.f * (f->height + f->rise * flight);
        }
        MtxF model;
        CwIceRelease_Model(&model, &parent, angle, radius, height);
        Matrix_MtxFToMtx(&model, &frame->matrices[i]);
        for (int axis = 0; axis < 4; ++axis)
            depth[i][axis] =
                model.mf[axis][0] * forward.x + model.mf[axis][1] * forward.y + model.mf[axis][2] * forward.z;
    }
    FrameInterpolation_RecordCloseChild();
    float glintX = cosf(spin + 1.5f), glintZ = -sinf(spin + 1.5f);
    CwIceSortEntry order[CW_ICE_MAX_STRIPS];
    for (int i = 0; i < mesh->stripCount; ++i) {
        const CwIceStrip* strip = &mesh->strips[i];
        const float* axis = depth[strip->model];
        order[i].index = i;
        order[i].depth = axis[3] + axis[0] * strip->center[0] + axis[1] * strip->center[1] + axis[2] * strip->center[2];
        if (strip->first < mesh->dynamicStart)
            continue;
        Vtx* vertices = animated + (strip->first - mesh->dynamicStart);
        for (int j = 0; j < strip->count; ++j) {
            Vtx* v = &vertices[j];
            if (strip->model >= CW_ICE_FIRST_FLECK) {
                v->v.cn[3] = (uint8_t)lroundf(255.f * (.90f - .27f * flight));
            } else {
                float x = v->v.ob[0], z = v->v.ob[2];
                float glint = fmaxf(0.f, (x * glintX + z * glintZ) / sqrtf(x * x + z * z));
                float g2 = glint * glint;
                int shade = (int)lroundf(v->v.cn[0] + strip->glint * g2 * g2 * glint);
                v->v.cn[0] = v->v.cn[1] = v->v.cn[2] = (uint8_t)(shade > 255 ? 255 : shade);
            }
        }
    }
    qsort(order, mesh->stripCount, sizeof(order[0]), CwIceRelease_BackToFront);
    for (int i = 0; i <= CW_ICE_SOLID; ++i)
        CwIceRelease_Material(frame->materials[i], i, phase, fminf(fmaxf(phase, 0.f), 2.f * alpha));

    OPEN_DISPS(gfx);
    gDPPipeSync(POLY_XLU_DISP++);
    gDPSetCycleType(POLY_XLU_DISP++, G_CYC_2CYCLE);
    gDPSetRenderMode(POLY_XLU_DISP++, G_RM_PASS, G_RM_ZB_XLU_SURF2);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_FOG | G_LIGHTING | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(POLY_XLU_DISP++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);
    gDPSetTextureLUT(POLY_XLU_DISP++, G_TT_NONE);
    gDPSetTextureFilter(POLY_XLU_DISP++, G_TF_BILERP);
    gDPSetAlphaCompare(POLY_XLU_DISP++, G_AC_NONE);
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, (primary >> 16) & 255, (primary >> 8) & 255, primary & 255,
                    (int)(255 * alpha));
    gDPSetEnvColor(POLY_XLU_DISP++, (environment >> 16) & 255, (environment >> 8) & 255, environment & 255, 255);
    int material = -1, model = -1;
    for (int i = 0; i < mesh->stripCount; ++i) {
        const CwIceStrip* strip = &mesh->strips[order[i].index];
        if (model != strip->model) {
            model = strip->model;
            gSPMatrix(POLY_XLU_DISP++, &frame->matrices[model], G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        }
        if (material != strip->material) {
            material = strip->material;
            gSPDisplayList(POLY_XLU_DISP++, frame->materials[material]);
        }
        const Vtx* vertices = strip->first < mesh->dynamicStart ? mesh->vertices + strip->first
                                                                : animated + (strip->first - mesh->dynamicStart);
        gSPVertex(POLY_XLU_DISP++, (uintptr_t)vertices, strip->count, 0);
        int lanes = strip->lanes;
        if (lanes == 0) {
            gSP2Triangles(POLY_XLU_DISP++, 0, 1, 4, 0, 1, 2, 4, 0);
            gSP2Triangles(POLY_XLU_DISP++, 2, 3, 4, 0, 3, 0, 4, 0);
        } else {
            for (int row = 0; row < strip->count - lanes; row += lanes) {
                for (int lane = 0; lane < lanes - 1; ++lane) {
                    int a = row + lane;
                    gSP2Triangles(POLY_XLU_DISP++, a, a + lanes, a + lanes + 1, 0, a, a + lanes + 1, a + 1, 0);
                }
            }
        }
    }
    gSPMatrix(POLY_XLU_DISP++, &frame->matrices[0], G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gDPPipeSync(POLY_XLU_DISP++);
#ifdef CW_SPIN_HOST_MM
    Gfx_SetupDL25_Xlu(gfx);
#else
    Gfx_SetupDL_25Xlu(gfx);
#endif
    CLOSE_DISPS(gfx);
    return 1;
}
#endif
