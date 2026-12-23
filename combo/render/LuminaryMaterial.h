#ifndef COMBO_LUMINARY_MATERIAL_H
#define COMBO_LUMINARY_MATERIAL_H

// Paired local-player draw scope. Mode 2 retains native material alpha,
// supports the echo's plain model-opacity scope, and never uses scene copies.
#define LuminaryMaterial_Push(opa, xlu)                            \
    do {                                                           \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | (2)); \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | (2)); \
    } while (0)
#define LuminaryMaterial_Pop(opa, xlu)                             \
    do {                                                           \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | (0)); \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | (0)); \
    } while (0)
#endif
