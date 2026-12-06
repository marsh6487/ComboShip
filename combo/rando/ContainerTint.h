#pragma once

#ifdef __cplusplus
extern "C" {
#endif

u32 OOT_GetCowContainerTint(Actor* actor, PlayState* play);
u32 OOT_GetBeehiveContainerTint(Actor* actor);
u32 OOT_GetGoldSkulltulaContainerTint(Actor* actor, PlayState* play);
u32 MM_GetContainerTint(Actor* actor, PlayState* play);

#ifdef __cplusplus
}
#else

static inline Gfx* ContainerTint_Begin(Gfx* gfx, u32 tint) {
    if (tint) {
        gDPSetGrayscaleColor(gfx++, (tint >> 16) & 0xFF, (tint >> 8) & 0xFF, tint & 0xFF, 255);
        gSPGrayscale(gfx++, true);
    }
    return gfx;
}

static inline Gfx* ContainerTint_End(Gfx* gfx, u32 tint) {
    if (tint) {
        gSPGrayscale(gfx++, false);
    }
    return gfx;
}

static inline void ContainerTint_DrawOpa(PlayState* play, Gfx* dList, u32 tint) {
    if (!tint) {
        Gfx_DrawDListOpa(play, dList);
        return;
    }
    OPEN_DISPS(play->state.gfxCtx);
    POLY_OPA_DISP = ContainerTint_Begin(POLY_OPA_DISP, tint);
    Gfx_DrawDListOpa(play, dList);
    POLY_OPA_DISP = ContainerTint_End(POLY_OPA_DISP, tint);
    CLOSE_DISPS(play->state.gfxCtx);
}
#endif
