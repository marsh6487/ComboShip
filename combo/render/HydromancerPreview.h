#ifndef COMBO_HYDROMANCER_PREVIEW_H
#define COMBO_HYDROMANCER_PREVIEW_H

#include "../gameplay/PlayerGraphicsPreferences.h"

static inline int HydromancerPreview_Mode(const char* cvar) {
    int mode = CVarGetInteger(cvar, 0);
    return mode == 1 || mode == 2 ? 1 : 0;
}

#define HydromancerPreview_Push(opa, xlu, mode)                         \
    do {                                                                \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | ((mode))); \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | ((mode))); \
    } while (0)
#define HydromancerPreview_Pop(opa, xlu) HydromancerPreview_Push(opa, xlu, 0)
#endif
