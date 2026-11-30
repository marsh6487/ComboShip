// TU glue: include after native engine/GBI declarations.
#ifndef COMBO_SPIN_ATTACK_ACCENTS_DRAW_H
#define COMBO_SPIN_ATTACK_ACCENTS_DRAW_H
#include "SpinAttackAccents.h"
#include <libultraship/bridge/resourcebridge.h>
#include "SpinAttackAccentNative.h"

static inline void* CwSpinDraw_Alloc(GraphicsContext* gfx, size_t bytes) {
#ifdef CW_SPIN_HOST_MM
    return GRAPH_ALLOC(gfx, bytes);
#else
    return Graph_Alloc(gfx, bytes);
#endif
}

static inline int CwSpinAccents_DrawPass(PlayState* play, uint8_t element, int great, float phase, float alpha,
                                         size_t limit, uint32_t tint, int charge) {
    static const Color_RGB8 burstPrimary[] = { { 255, 229, 151 }, { 206, 247, 255 }, { 255, 255, 237 } };
    static const Color_RGB8 burstEnvironment[] = { { 220, 88, 20 }, { 100, 183, 232 }, { 250, 211, 95 } };
    int brightBurst = !charge && tint == 0;
    CwSpinAccentParticle particles[CW_SPIN_ACCENT_MAX];
    size_t count = charge ? CwSpinAccents_BuildCharge(element, great, phase, alpha, particles, limit)
                          : CwSpinAccents_Build(element, great, phase, alpha, particles, limit);
    if (count == 0)
        return 0;
    // Dark Energy's sparse red sparks use the native sparkle, while retaining
    // their existing Fire-derived deterministic motion and shared budget.
    uint8_t materialElement = tint != 0 && element == 1 ? 3 : element;
    const char* path = materialElement == 1 ? gEffFire2DL : materialElement == 2 ? gEffIceFragment1DL : gEffSparklesDL;
    Gfx* source = (Gfx*)ResourceGetDataByName(path);
    size_t bytes = ResourceGetSizeByName(path);
    Gfx scrollCheck[12];
    if (!source || bytes == 0 || bytes % sizeof(Gfx) ||
        !CwSpinAccents_NativeMaterial(NULL, source, bytes / sizeof(Gfx), scrollCheck))
        return 0;
    typedef struct {
        Mtx model;
        LookAt lookAt;
    } AccentFrame;
    // Reserve space for frame storage, debug markers and the XLU setup/restore.
    // Keep as many particles as fit if another effect has filled either arena.
    GraphicsContext* gfx = play->state.gfxCtx;
    uintptr_t opaHead = (uintptr_t)gfx->polyOpa.p;
    uintptr_t opaTail = (uintptr_t)gfx->polyOpa.d;
    uintptr_t xluHead = (uintptr_t)gfx->polyXlu.p;
    uintptr_t xluTail = (uintptr_t)gfx->polyXlu.d;
    size_t fixedBytes = sizeof(Mtx) + bytes + 12 * sizeof(Gfx);
    size_t opaMarkers = 2 * sizeof(Gfx);
    size_t xluOverhead = 16 * sizeof(Gfx);
    if (opaTail < opaHead || opaTail - opaHead < opaMarkers || xluTail < xluHead || xluTail - xluHead < xluOverhead)
        return 0;
    size_t opaBytes = (opaTail - opaHead - opaMarkers) & ~(size_t)15;
    if (opaBytes < fixedBytes)
        return 0;
    size_t matrixLimit = (opaBytes - fixedBytes) / sizeof(AccentFrame);
    size_t commandsPerParticle = materialElement == 2 ? 6 : 5;
    size_t commandLimit = (xluTail - xluHead - xluOverhead) / (commandsPerParticle * sizeof(Gfx));
    if (count > matrixLimit)
        count = matrixLimit;
    if (count > commandLimit)
        count = commandLimit;
    if (count == 0)
        return 0;
    size_t frameBytes = count * sizeof(AccentFrame);
    AccentFrame* frames = (AccentFrame*)CwSpinDraw_Alloc(gfx, frameBytes + fixedBytes);
    if (!frames)
        return 0;
    Mtx* restore = (Mtx*)((uint8_t*)frames + frameBytes);
    Gfx* material = (Gfx*)(restore + 1);
    Gfx* scroll = (Gfx*)((uint8_t*)material + bytes);
    CwSpinAccents_NativeScroll(scroll, materialElement, play->gameplayFrames);
    CwSpinAccents_NativeMaterial(material, source, bytes / sizeof(Gfx), scroll);
    MtxF parent;
    Matrix_Get(&parent);
    Matrix_MtxFToMtx(&parent, restore);
    for (size_t i = 0; i < count; ++i) {
        CwSpinAccentParticle* p = &particles[i];
        if (brightBurst) {
            p->size *= materialElement == 3 ? 1.45f : 1.18f;
            // Lift the middle of the fade while keeping both endpoints.
            p->a = (uint8_t)(p->a + (255 - p->a) * p->a * (0.75f / 255.0f));
        }
        if (tint != 0) {
            p->r = (uint8_t)(tint >> 16);
            p->g = (uint8_t)(tint >> 8);
            p->b = (uint8_t)tint;
        }
        MtxF model;
        CwSpinAccents_NativeModel(&model, &parent, &play->billboardMtxF, p, materialElement, phase, i);
        Matrix_MtxFToMtx(&model, &frames[i].model);
        if (materialElement == 2) {
            Vec3f position = { model.xw, model.yw, model.zw };
            float eyeX = play->view.eye.x;
            if (eyeX == position.x && play->view.eye.z == position.z)
                eyeX += 0.001f;
            Mtx unused;
            Hilite hilite;
            Vec3f light = { (float)play->envCtx.dirLight1.params.dir.x, (float)play->envCtx.dirLight1.params.dir.y,
                            (float)play->envCtx.dirLight1.params.dir.z };
            guLookAtHilite(&unused, &frames[i].lookAt, &hilite, eyeX, play->view.eye.y, play->view.eye.z, position.x,
                           position.y, position.z, 0, 1, 0, light.x, light.y, light.z, light.x, light.y, light.z, 16,
                           16);
        }
    }
    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(POLY_XLU_DISP++);
#ifdef CW_SPIN_HOST_MM
    Gfx_SetupDL25_Xlu(play->state.gfxCtx);
#else
    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
#endif
    gSPClearGeometryMode(POLY_XLU_DISP++, G_FOG | G_LIGHTING | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    for (size_t i = 0; i < count; ++i) {
        CwSpinAccentParticle* p = &particles[i];
        gDPPipeSync(POLY_XLU_DISP++);
        gSPMatrix(POLY_XLU_DISP++, &frames[i].model, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        Color_RGB8 primary = { p->r, p->g, p->b };
        Color_RGB8 environment = { p->r, (uint8_t)(p->g / 5), (uint8_t)(p->b / 4) };
        if (materialElement == 2)
            environment = (Color_RGB8){ 0, 50, 100 };
        if (brightBurst) {
            primary = burstPrimary[materialElement - 1];
            environment = burstEnvironment[materialElement - 1];
        }
        gDPSetPrimColor(POLY_XLU_DISP++, 0, 0x80, primary.r, primary.g, primary.b, p->a);
        gDPSetEnvColor(POLY_XLU_DISP++, environment.r, environment.g, environment.b, materialElement == 2 ? p->a : 0);
        if (materialElement == 2)
            gSPLookAt(POLY_XLU_DISP++, &frames[i].lookAt);
        gSPDisplayList(POLY_XLU_DISP++, material);
    }
    gSPMatrix(POLY_XLU_DISP++, restore, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    // Subsequent charge glows/actors start from the same native XLU setup.
#ifdef CW_SPIN_HOST_MM
    Gfx_SetupDL25_Xlu(play->state.gfxCtx);
#else
    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
#endif
    CLOSE_DISPS(play->state.gfxCtx);
    return 1;
}

static inline int CwSpinAccents_DrawLimited(PlayState* play, uint8_t element, int great, float phase, float alpha,
                                            size_t limit, uint32_t tint) {
    return CwSpinAccents_DrawPass(play, element, great, phase, alpha, limit, tint, 0);
}

static inline int CwSpinAccents_DrawCharge(PlayState* play, uint8_t element, int great, float phase, float alpha) {
    return CwSpinAccents_DrawPass(play, element, great, phase, alpha, great ? 8 : 4, 0, 1);
}

static inline int CwSpinAccents_Draw(PlayState* play, uint8_t element, int great, float phase, float alpha) {
    return CwSpinAccents_DrawLimited(play, element, great, phase, alpha, CwSpinAccents_BurstCount(great), 0);
}
#endif
