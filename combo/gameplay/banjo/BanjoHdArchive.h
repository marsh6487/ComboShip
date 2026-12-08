#ifndef COMBO_BANJO_HD_ARCHIVE_H
#define COMBO_BANJO_HD_ARCHIVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BANJO_HD_ARCHIVE_ROOT "objects/object_banjo_hd/"
#define BANJO_HD_MAX_VERTICES 60000u
#define BANJO_HD_MAX_SAMPLES 256u

#ifdef __cplusplus
extern "C" {
#endif

// Returns zero when the active game's mounted pack is unavailable. Check before using cached bytes.
uint64_t BanjoHdArchive_Generation(const char* owner);

// Bytes are owned by the bridge until the archive generation changes. Call on the game thread.
const uint8_t* BanjoHdArchive_Load(const char* owner, const char* entry, size_t* size);

#ifdef __cplusplus
}
#endif

#endif
