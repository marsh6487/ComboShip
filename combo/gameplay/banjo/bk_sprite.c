#include "bk_sprite.h"

#include <stdlib.h>

#include "bk_assets.h"
#include "bk_bytes.h"

enum {
    SPRITE_HEADER_BYTES = 16,
    FRAME_HEADER_BYTES = 20,
    CHUNK_HEADER_BYTES = 8,
    SPRITE_RGBA16 = 0x400,
    SPRITE_RGBA32 = 0x800,
    MAX_SPRITE_DIMENSION = 64,
    MAX_TMEM_BYTES = 4096,
};

static bool DecodeFrame(BkSpriteFrame* frame, const uint8_t* data, uint32_t start, uint32_t end,
                        unsigned bytesPerTexel) {
    if (end < start || end - start < FRAME_HEADER_BYTES) {
        return false;
    }
    const uint8_t* header = data + start;
    *frame = (BkSpriteFrame){ .originX = BkBytes_S16(header),
                              .originY = BkBytes_S16(header + 2),
                              .width = BkBytes_U16(header + 4),
                              .height = BkBytes_U16(header + 6),
                              .chunkCount = BkBytes_U16(header + 8) };
    if (frame->width == 0 || frame->width > MAX_SPRITE_DIMENSION || frame->height == 0 ||
        frame->height > MAX_SPRITE_DIMENSION || frame->originX < -MAX_SPRITE_DIMENSION ||
        frame->originX > MAX_SPRITE_DIMENSION || frame->originY < -MAX_SPRITE_DIMENSION ||
        frame->originY > MAX_SPRITE_DIMENSION || frame->chunkCount == 0 || frame->chunkCount > BK_SPRITE_MAX_CHUNKS) {
        return false;
    }

    uint32_t cursor = start + FRAME_HEADER_BYTES;
    for (uint16_t i = 0; i < frame->chunkCount; i++) {
        if (cursor > end || end - cursor < CHUNK_HEADER_BYTES) {
            return false;
        }
        const uint8_t* chunkData = data + cursor;
        BkSpriteChunk* chunk = &frame->chunks[i];
        *chunk = (BkSpriteChunk){ .x = BkBytes_S16(chunkData),
                                  .y = BkBytes_S16(chunkData + 2),
                                  .width = BkBytes_U16(chunkData + 4),
                                  .height = BkBytes_U16(chunkData + 6) };
        const uint32_t afterHeader = cursor + CHUNK_HEADER_BYTES;
        const uint32_t padding = (8 - (afterHeader & 7)) & 7;
        if (padding > end - afterHeader || chunk->width == 0 || chunk->width > MAX_SPRITE_DIMENSION ||
            chunk->height == 0 || chunk->height > MAX_SPRITE_DIMENSION || chunk->x < -MAX_SPRITE_DIMENSION ||
            chunk->x > MAX_SPRITE_DIMENSION || chunk->y < -MAX_SPRITE_DIMENSION || chunk->y > MAX_SPRITE_DIMENSION) {
            return false;
        }
        cursor = afterHeader + padding;
        const uint32_t rowBytes = chunk->width * bytesPerTexel;
        const uint32_t tmemBytes = ((rowBytes + 7) & ~7u) * chunk->height;
        const uint32_t size = rowBytes * chunk->height;
        if (tmemBytes > MAX_TMEM_BYTES || size > end - cursor) {
            return false;
        }
        chunk->pixels = data + cursor;
        cursor += size;
    }
    return true;
}

bool BkSprite_Decode(BkSprite* sprite, const uint8_t* data, uint32_t size) {
    if (data == NULL || size < SPRITE_HEADER_BYTES) {
        return false;
    }
    const uint16_t frames = BkBytes_U16(data);
    const uint16_t format = BkBytes_U16(data + 2);
    const uint32_t base = SPRITE_HEADER_BYTES + frames * sizeof(uint32_t);
    if (frames == 0 || frames > BK_SPRITE_MAX_FRAMES || base >= size ||
        (format != SPRITE_RGBA16 && format != SPRITE_RGBA32)) {
        return false;
    }
    BkSprite decoded = { .frameCount = frames, .bytesPerTexel = format == SPRITE_RGBA16 ? 2 : 4 };
    for (uint16_t i = 0; i < frames; i++) {
        const uint8_t* offset = data + SPRITE_HEADER_BYTES + i * sizeof(uint32_t);
        const uint32_t start = BkBytes_U32(offset);
        const uint32_t end = i + 1 < frames ? BkBytes_U32(offset + sizeof(uint32_t)) : size - base;
        if (start > size - base || end > size - base ||
            !DecodeFrame(&decoded.frames[i], data, base + start, base + end, decoded.bytesPerTexel)) {
            return false;
        }
    }
    *sprite = decoded;
    return true;
}

bool BkSprite_Load(BkSprite* sprite, uint16_t assetId) {
    uint32_t size;
    uint8_t* data = BkAssets_Load(assetId, &size);
    if (!BkSprite_Decode(sprite, data, size)) {
        free(data);
        return false;
    }
    sprite->data = data;
    return true;
}

void BkSprite_Free(BkSprite* sprite) {
    free(sprite->data);
    *sprite = (BkSprite){ 0 };
}
