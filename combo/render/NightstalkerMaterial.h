#ifndef COMBO_NIGHTSTALKER_MATERIAL_H
#define COMBO_NIGHTSTALKER_MATERIAL_H

// Scope to the local humanoid mesh on both native display-list streams.
// Veil and blink use screen-door coverage in the material (no change to
// scene blend/depth state). The Ambush transfer skips local triangle submission
// entirely. Invalid phases deliberately select the base.
#define NIGHTSTALKER_MATERIAL_BASE 6
#define NIGHTSTALKER_MATERIAL_VEIL 7
#define NIGHTSTALKER_MATERIAL_BLINK 8
#define NIGHTSTALKER_MATERIAL_HIDDEN 9
#define NightstalkerMaterial_Push(opa, xlu, phase)                                                               \
    do {                                                                                                         \
        const int _nightstalkerPhase = (phase);                                                                  \
        const int _nightstalkerMode =                                                                            \
            _nightstalkerPhase == 1                                                                              \
                ? NIGHTSTALKER_MATERIAL_VEIL                                                                     \
                : (_nightstalkerPhase == 2                                                                       \
                       ? NIGHTSTALKER_MATERIAL_BLINK                                                             \
                       : (_nightstalkerPhase == 3 ? NIGHTSTALKER_MATERIAL_HIDDEN : NIGHTSTALKER_MATERIAL_BASE)); \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | (_nightstalkerMode));                               \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | (_nightstalkerMode));                               \
    } while (0)
#define NightstalkerMaterial_Pop(opa, xlu)                         \
    do {                                                           \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | (0)); \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | (0)); \
    } while (0)
#endif
