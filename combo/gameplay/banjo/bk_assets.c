#include "bk_assets.h"

#include <stdlib.h>
#include <string.h>

#include "bk_bytes.h"
#include "bk_inflate.h"

#define ASSET_TABLE 0x5E90
#define ASSET_TABLE_HEADER_SIZE 8
#define ASSET_META_SIZE 8
#define ASSET_FLAG_COMPRESSED 0x0001
#define RAREZIP_HEADER_SIZE 6

static const uint8_t* sRom;
static uint32_t sRomSize;

void BkAssets_SetRom(const uint8_t* rom, uint32_t size) {
    sRom = rom;
    sRomSize = size;
}

static const uint8_t* GetMeta(uint32_t assetId) {
    return sRom + ASSET_TABLE + ASSET_TABLE_HEADER_SIZE + assetId * ASSET_META_SIZE;
}

static uint8_t* LoadCompressed(const uint8_t* packed, uint32_t packedSize, uint32_t* outSize) {
    if (packedSize < RAREZIP_HEADER_SIZE) {
        return NULL;
    }

    const uint32_t size = BkBytes_U32(packed + 2);
    uint8_t* data = malloc(size);

    if (data == NULL) {
        return NULL;
    }
    if (!BkInflate_Decode(packed + RAREZIP_HEADER_SIZE, packedSize - RAREZIP_HEADER_SIZE, data, size)) {
        free(data);
        return NULL;
    }
    *outSize = size;
    return data;
}

uint8_t* BkAssets_Load(uint16_t assetId, uint32_t* outSize) {
    const uint32_t tableStart = ASSET_TABLE + ASSET_TABLE_HEADER_SIZE;
    if (outSize == NULL) {
        return NULL;
    }
    *outSize = 0;
    if (sRom == NULL || sRomSize < tableStart) {
        return NULL;
    }
    const uint32_t count = BkBytes_U32(sRom + ASSET_TABLE);
    if (count > (sRomSize - tableStart) / ASSET_META_SIZE || assetId + 1u >= count) {
        return NULL;
    }

    const uint32_t dataStart = tableStart + count * ASSET_META_SIZE;
    const uint32_t offset = BkBytes_U32(GetMeta(assetId));
    // Each marker locates its asset. The next marker, including the terminal marker, gives its end.
    const uint32_t nextOffset = BkBytes_U32(GetMeta(assetId + 1u));
    const uint16_t flags = BkBytes_U16(GetMeta(assetId) + 4);

    if (nextOffset <= offset || nextOffset > sRomSize - dataStart) {
        return NULL;
    }
    const uint32_t packedSize = nextOffset - offset;
    if (flags & ASSET_FLAG_COMPRESSED) {
        return LoadCompressed(sRom + dataStart + offset, packedSize, outSize);
    }

    uint8_t* data = malloc(packedSize);

    if (data != NULL) {
        memcpy(data, sRom + dataStart + offset, packedSize);
        *outSize = packedSize;
    }
    return data;
}
