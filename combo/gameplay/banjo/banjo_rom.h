#ifndef COMBO_BANJO_ROM_H
#define COMBO_BANJO_ROM_H

#include <stdbool.h>
#include <stdint.h>

#define BANJO_ROM_SIZE 0x1000000u

#ifdef __cplusplus
extern "C" {
#endif

// Loads a USA or USA Rev 1 dump from a UTF-8 path. The first valid ROM stays resident for the process lifetime.
bool BanjoRom_Load(const char* path);
const uint8_t* BanjoRom_Get(void);

#ifdef __cplusplus
}
#endif

#endif
