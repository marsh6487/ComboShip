#ifndef COMBO_ZEPHYR_MATERIAL_H
#define COMBO_ZEPHYR_MATERIAL_H

// Emerald current material: local model scope, paired around both native
// display-list streams. Native model-opacity can be scoped within this one.
#define ZEPHYR_MATERIAL_MODE 5
#define ZephyrMaterial_Push(opa, xlu)                                                 \
    do {                                                                              \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | (ZEPHYR_MATERIAL_MODE)); \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | (ZEPHYR_MATERIAL_MODE)); \
    } while (0)
#define ZephyrMaterial_Pop(opa, xlu)                               \
    do {                                                           \
        gSPHydromancerMaterial((opa)++, MEDALLION_EYES_OPA | (0)); \
        gSPHydromancerMaterial((xlu)++, MEDALLION_EYES_XLU | (0)); \
    } while (0)
#endif
