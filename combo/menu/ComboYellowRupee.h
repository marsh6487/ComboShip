#ifndef COMBO_YELLOW_RUPEE_H
#define COMBO_YELLOW_RUPEE_H

#include <stdint.h>
#include <string.h>

#define COMBO_YELLOW_RUPEE_OOT_COSMETIC "Consumable.YellowRupee"
#define COMBO_YELLOW_RUPEE_MM_COSMETIC "Collectibles.RupeeYellow"
#define COMBO_YELLOW_RUPEE_DEFAULT_RGB 255, 224, 50

// Pick one quarter of eligible blue drops using their spawn location and scene.
// The actor records this once so its appearance and value agree when it moves.
static inline int ComboYellowRupee_IsVariant(int blue, int32_t scene, float x, float y, float z) {
#ifdef COMBO_BUILD
    if (!blue) {
        return 0;
    }

    uint32_t xBits;
    uint32_t yBits;
    uint32_t zBits;
    memcpy(&xBits, &x, sizeof(xBits));
    memcpy(&yBits, &y, sizeof(yBits));
    memcpy(&zBits, &z, sizeof(zBits));

    uint32_t hash = (uint32_t)scene * 0x9E3779B1u;
    hash ^= xBits * 0x85EBCA77u;
    hash ^= yBits * 0xC2B2AE3Du;
    hash ^= zBits * 0x27D4EB2Fu;
    hash ^= hash >> 16;
    hash *= 0x7FEB352Du;
    hash ^= hash >> 15;
    return (hash & 3u) == 0;
#else
    (void)blue;
    (void)scene;
    (void)x;
    (void)y;
    (void)z;
    return 0;
#endif
}

#ifdef COMBO_BUILD
struct PlayState;
#ifdef __cplusplus
extern "C" {
#endif
void ComboYellowRupee_DrawDrop3D(struct PlayState* play);
void MM_ComboYellowRupee_DrawDrop3D(struct PlayState* play);
#ifdef __cplusplus
}
#endif
#endif

#endif
