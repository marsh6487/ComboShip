#pragma once

#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define LIVING_THUMB_WIDTH 48
#define LIVING_THUMB_HEIGHT 32
#define LIVING_THUMB_BYTES (LIVING_THUMB_WIDTH * LIVING_THUMB_HEIGHT * 2)

// Immutable, aligned native RGBA5551 texture; null if the destination is unknown.
const uint8_t* OOT_LivingFileSelect_GetThumbnail(int32_t scene);
const uint8_t* MM_LivingFileSelect_GetThumbnail(int32_t entrance);
// Combined menu dispatches to the persisted foreground game, never a guessed destination.
const uint8_t* OOT_LivingFileSelect_GetSlotThumbnail(int32_t slot, int32_t savedScene, int32_t entrance, int32_t age,
                                                     int32_t remember, int32_t mmEntrance);
int32_t OOT_LivingFileSelect_Destination(int32_t savedScene, int32_t entrance, int32_t age, int32_t remember);
int32_t MM_LivingFileSelect_Destination(int32_t entrance);

#ifdef __cplusplus
}
#endif
