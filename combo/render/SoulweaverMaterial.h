#ifndef COMBO_SOULWEAVER_MATERIAL_H
#define COMBO_SOULWEAVER_MATERIAL_H

// Both roles share the view-normal/eye-aperture material path, but have distinct
// palettes. Pair around the complete local model (including child material DLs).
// Native model-opacity scopes may be nested inside the material scope to fade.
#define SOULWEAVER_MATERIAL_ACTIVE 3
#define SOULWEAVER_MATERIAL_ECHO 4
#define SoulweaverMaterial_Push(opa, xlu, mode)                         \
    do {                                                                \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | ((mode))); \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | ((mode))); \
    } while (0)
#define SoulweaverMaterial_Pop(opa, xlu)                           \
    do {                                                           \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | (0)); \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | (0)); \
    } while (0)
#endif
