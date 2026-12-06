#include "banjo_rom.h"

#include <stdlib.h>

#include "../CrossoverAssetPath.h"
#include "bk_assets.h"
#include "bk_bytes.h"

#define BANJO_ROM_USA_CRC32 0xAD429961u
#define BANJO_ROM_USA_REV1_CRC32 0xFB7FFB10u
#define ROM_MAGIC_BIG_ENDIAN 0x80371240u
#define ROM_MAGIC_BYTE_SWAPPED 0x37804012u
#define ROM_MAGIC_LITTLE_ENDIAN 0x40123780u

static uint8_t* sRom;

static uint32_t CalculateCrc32(const uint8_t* rom) {
    uint32_t table[256];
    for (uint32_t index = 0; index < 256; ++index) {
        uint32_t value = index;
        for (uint32_t bit = 0; bit < 8; ++bit) {
            value = (value & 1u) ? (0xEDB88320u ^ (value >> 1)) : (value >> 1);
        }
        table[index] = value;
    }

    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t offset = 0; offset < BANJO_ROM_SIZE; ++offset) {
        crc = table[(crc ^ rom[offset]) & 0xFFu] ^ (crc >> 8);
    }
    return ~crc;
}

static void ReverseRomWords(uint8_t* rom, uint32_t wordSize) {
    for (uint32_t offset = 0; offset < BANJO_ROM_SIZE; offset += wordSize) {
        for (uint32_t low = 0; low < wordSize / 2; ++low) {
            const uint32_t high = wordSize - 1 - low;
            const uint8_t saved = rom[offset + low];
            rom[offset + low] = rom[offset + high];
            rom[offset + high] = saved;
        }
    }
}

static bool NormalizeRom(uint8_t* rom) {
    switch (BkBytes_U32(rom)) {
        case ROM_MAGIC_BIG_ENDIAN:
            break;
        case ROM_MAGIC_BYTE_SWAPPED:
            ReverseRomWords(rom, 2);
            break;
        case ROM_MAGIC_LITTLE_ENDIAN:
            ReverseRomWords(rom, 4);
            break;
        default:
            return false;
    }
    // Both revisions use the same asset table and player model / animation IDs.
    const uint32_t crc = CalculateCrc32(rom);
    return crc == BANJO_ROM_USA_CRC32 || crc == BANJO_ROM_USA_REV1_CRC32;
}

bool BanjoRom_Load(const char* path) {
    if (sRom != NULL) {
        return true;
    }
    if (path == NULL || *path == '\0') {
        return false;
    }
    FILE* file = Nei_OpenCrossoverFile(path);
    if (file == NULL) {
        return false;
    }

    uint8_t* rom = malloc(BANJO_ROM_SIZE);
    const bool readComplete =
        rom != NULL && fread(rom, 1, BANJO_ROM_SIZE, file) == BANJO_ROM_SIZE && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!readComplete || !NormalizeRom(rom)) {
        free(rom);
        return false;
    }

    sRom = rom;
    BkAssets_SetRom(sRom, BANJO_ROM_SIZE);
    return true;
}

const uint8_t* BanjoRom_Get(void) {
    return sRom;
}
