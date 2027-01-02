#ifndef COMBO_MEDALLION_COSMETIC_DRAW_H
#define COMBO_MEDALLION_COSMETIC_DRAW_H

#include "../gameplay/MedallionAppearance.h"

/* The named eye mode captures the actual eye aperture and adds external
 * animated wisps. The untagged material keeps the same iris and body shader
 * without queuing those wisps. Always pair both command streams. */
#define MedallionCosmetic_Push(opa, xlu, mode, flags)                                                       \
    do {                                                                                                    \
        const int _cosmeticEyeFlames = !((flags)&MEDALLION_COSMETIC_NO_EYE_FLAMES);                         \
        const int _cosmeticMaterial = (mode);                                                               \
        gSPHydromancerMaterial((opa)++, (_cosmeticEyeFlames ? MEDALLION_EYES_OPA : 0) | _cosmeticMaterial); \
        gSPHydromancerMaterial((xlu)++, (_cosmeticEyeFlames ? MEDALLION_EYES_XLU : 0) | _cosmeticMaterial); \
    } while (0)
#define MedallionCosmetic_Pop(opa, xlu, flags) MedallionCosmetic_Push(opa, xlu, 0, flags)

#endif
