#ifndef BK_SPRITE_H
#define BK_SPRITE_H

#include <stdbool.h>
#include <stdint.h>

enum { BK_SPRITE_MAX_FRAMES = 10, BK_SPRITE_MAX_CHUNKS = 4 };

typedef struct {
    int16_t x, y;
    uint16_t width, height;
    const uint8_t* pixels;
} BkSpriteChunk;

typedef struct {
    int16_t originX, originY;
    uint16_t width, height, chunkCount;
    BkSpriteChunk chunks[BK_SPRITE_MAX_CHUNKS];
} BkSpriteFrame;

typedef struct {
    uint8_t* data;
    uint16_t frameCount;
    uint8_t bytesPerTexel; // RGBA16 or RGBA32 in the ROM's byte order.
    BkSpriteFrame frames[BK_SPRITE_MAX_FRAMES];
} BkSprite;

bool BkSprite_Decode(BkSprite* sprite, const uint8_t* data, uint32_t size);
bool BkSprite_Load(BkSprite* sprite, uint16_t assetId);
void BkSprite_Free(BkSprite* sprite);

#endif
