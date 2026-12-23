#ifndef COMBO_PYREBORN_MATERIAL_H
#define COMBO_PYREBORN_MATERIAL_H

// Fire form material only scopes the local humanoid mesh (both streams).
// Preserve the native outfit geometry, opacity, alpha and depth state.
// The fire ability effects themselves must be drawn after this scope pops.
#define PYREBORN_MATERIAL_MODE 10
#define PyrebornMaterial_Push(opa, xlu)                                                 \
    do {                                                                                \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | (PYREBORN_MATERIAL_MODE)); \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | (PYREBORN_MATERIAL_MODE)); \
    } while (0)
#define PyrebornMaterial_Pop(opa, xlu)                             \
    do {                                                           \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | (0)); \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | (0)); \
    } while (0)
#endif
