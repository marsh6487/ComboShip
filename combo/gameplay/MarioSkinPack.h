#ifndef COMBO_GAMEPLAY_MARIO_SKIN_PACK_H
#define COMBO_GAMEPLAY_MARIO_SKIN_PACK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    MARIO_SKIN_PACK_HEADER_SIZE = 24,
    MARIO_SKIN_PACK_MATERIAL_SIZE = 8,
    MARIO_SKIN_PACK_BATCH_SIZE = 16,
    MARIO_SKIN_PACK_VERTEX_SIZE = 14,
    MARIO_SKIN_PACK_TRIANGLE_SIZE = 3,
    MARIO_SKIN_PACK_MAX_BYTES = 16 * 1024 * 1024,
    MARIO_SKIN_PACK_MAX_MATERIALS = 32,
    MARIO_SKIN_PACK_MAX_BATCHES = 2048,
    MARIO_SKIN_PACK_MAX_VERTICES = 65536,
    MARIO_SKIN_PACK_MAX_TRIANGLES = 32768,
    MARIO_SKIN_PACK_MAX_BATCH_VERTICES = 32,
    MARIO_SKIN_PACK_MAX_BATCH_TRIANGLES = 255,
    MARIO_SKIN_PACK_MAX_TEXTURE_SIZE = 512,
    MARIO_SKIN_PACK_JOINT_COUNT = 20,
};

typedef struct MarioSkinPack {
    uint32_t materialCount;
    uint32_t batchCount;
    uint32_t vertexCount;
    uint32_t triangleCount;
    const uint8_t* materials;
    const uint8_t* batches;
    const uint8_t* vertices;
    const uint8_t* triangles;
    const uint8_t* materialPixels[MARIO_SKIN_PACK_MAX_MATERIALS];
} MarioSkinPack;

typedef struct MarioSkinMaterial {
    uint32_t width;
    uint32_t height;
    const uint8_t* pixels;
} MarioSkinMaterial;

typedef enum MarioSkinEyeFrame {
    MARIO_SKIN_EYES_OPEN,
    MARIO_SKIN_EYES_HALF_OPEN,
    MARIO_SKIN_EYES_CLOSED,
    MARIO_SKIN_EYE_FRAME_COUNT,
} MarioSkinEyeFrame;

typedef struct MarioSkinEyes {
    uint32_t width;
    uint32_t height;
    size_t frameSize;
    const uint8_t* frames[MARIO_SKIN_EYE_FRAME_COUNT];
} MarioSkinEyes;

typedef struct MarioSkinBatch {
    uint32_t materialIndex;
    uint32_t vertexOffset;
    uint32_t triangleOffset;
    uint16_t vertexCount;
    uint16_t triangleCount;
} MarioSkinBatch;

typedef struct MarioSkinVertex {
    int16_t x;
    int16_t y;
    int16_t z;
    int16_t s;
    int16_t t;
    uint8_t joint;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} MarioSkinVertex;

typedef struct MarioSkinTriangle {
    uint8_t index[3];
} MarioSkinTriangle;

static inline uint16_t MarioSkinPack_ReadU16(const uint8_t* bytes) {
    return (uint16_t)((uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8));
}

static inline uint32_t MarioSkinPack_ReadU32(const uint8_t* bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static inline int16_t MarioSkinPack_ReadS16(const uint8_t* bytes) {
    const uint16_t bits = MarioSkinPack_ReadU16(bytes);
    return (int16_t)(bits <= INT16_MAX ? (int32_t)bits : (int32_t)bits - 65536);
}

/* Accessors require a successfully parsed pack and an index within its corresponding table. */
static inline MarioSkinMaterial MarioSkin_GetMaterial(const MarioSkinPack* pack, uint32_t index) {
    const uint8_t* bytes = pack->materials + (size_t)index * MARIO_SKIN_PACK_MATERIAL_SIZE;
    const MarioSkinMaterial material = { MarioSkinPack_ReadU32(bytes), MarioSkinPack_ReadU32(bytes + 4),
                                         pack->materialPixels[index] };
    return material;
}

static inline MarioSkinBatch MarioSkin_GetBatch(const MarioSkinPack* pack, uint32_t index) {
    const uint8_t* bytes = pack->batches + (size_t)index * MARIO_SKIN_PACK_BATCH_SIZE;
    const MarioSkinBatch batch = { MarioSkinPack_ReadU32(bytes), MarioSkinPack_ReadU32(bytes + 4),
                                   MarioSkinPack_ReadU32(bytes + 8), MarioSkinPack_ReadU16(bytes + 12),
                                   MarioSkinPack_ReadU16(bytes + 14) };
    return batch;
}

static inline MarioSkinVertex MarioSkin_GetVertex(const MarioSkinPack* pack, uint32_t index) {
    const uint8_t* bytes = pack->vertices + (size_t)index * MARIO_SKIN_PACK_VERTEX_SIZE;
    const MarioSkinVertex vertex = { MarioSkinPack_ReadS16(bytes),
                                     MarioSkinPack_ReadS16(bytes + 2),
                                     MarioSkinPack_ReadS16(bytes + 4),
                                     MarioSkinPack_ReadS16(bytes + 6),
                                     MarioSkinPack_ReadS16(bytes + 8),
                                     bytes[10],
                                     bytes[11],
                                     bytes[12],
                                     bytes[13] };
    return vertex;
}

static inline MarioSkinTriangle MarioSkin_GetTriangle(const MarioSkinPack* pack, uint32_t index) {
    const uint8_t* bytes = pack->triangles + (size_t)index * MARIO_SKIN_PACK_TRIANGLE_SIZE;
    const MarioSkinTriangle triangle = { { bytes[0], bytes[1], bytes[2] } };
    return triangle;
}

static inline bool MarioSkinPack_TakeSection(const uint8_t** cursor, const uint8_t* end, uint32_t count, size_t stride,
                                             const uint8_t** section) {
    if (count > (size_t)(end - *cursor) / stride) {
        return false;
    }
    *section = *cursor;
    *cursor += (size_t)count * stride;
    return true;
}

static inline bool MarioSkinPack_IsTextureSize(uint32_t dimension) {
    return dimension != 0 && dimension <= MARIO_SKIN_PACK_MAX_TEXTURE_SIZE && (dimension & (dimension - 1)) == 0;
}

/* The optional MSKE entry holds the source eye textures in open, half-open, closed order. */
static inline bool MarioSkin_ParseEyes(const uint8_t* data, size_t size, MarioSkinEyes* out) {
    const size_t headerSize = 16;
    if (data == NULL || out == NULL || size < headerSize || memcmp(data, "MSKE", 4) != 0 ||
        MarioSkinPack_ReadU32(data + 4) != 1) {
        return false;
    }
    MarioSkinEyes eyes = { 0 };
    eyes.width = MarioSkinPack_ReadU32(data + 8);
    eyes.height = MarioSkinPack_ReadU32(data + 12);
    if (eyes.width < 4 || !MarioSkinPack_IsTextureSize(eyes.width) || !MarioSkinPack_IsTextureSize(eyes.height)) {
        return false;
    }
    eyes.frameSize = (size_t)eyes.width * eyes.height * 4;
    if (size != headerSize + MARIO_SKIN_EYE_FRAME_COUNT * eyes.frameSize) {
        return false;
    }
    for (uint32_t i = 0; i < MARIO_SKIN_EYE_FRAME_COUNT; ++i) {
        eyes.frames[i] = data + headerSize + i * eyes.frameSize;
        if (memcmp(eyes.frames[i], "__OTR__", 7) == 0) {
            return false;
        }
    }
    *out = eyes;
    return true;
}

/* The returned view borrows the bytes. Keep them alive while using it. */
static inline bool MarioSkin_ParsePack(const uint8_t* data, size_t size, MarioSkinPack* out) {
    const uint32_t magic = UINT32_C(0x4E4B534D); /* MSKN, little-endian. */
    if (data == NULL || out == NULL || size < MARIO_SKIN_PACK_HEADER_SIZE || size > MARIO_SKIN_PACK_MAX_BYTES ||
        MarioSkinPack_ReadU32(data) != magic || MarioSkinPack_ReadU32(data + 4) != 1) {
        return false;
    }

    MarioSkinPack pack = { MarioSkinPack_ReadU32(data + 8),
                           MarioSkinPack_ReadU32(data + 12),
                           MarioSkinPack_ReadU32(data + 16),
                           MarioSkinPack_ReadU32(data + 20),
                           NULL,
                           NULL,
                           NULL,
                           NULL,
                           { NULL } };
    if (pack.materialCount == 0 || pack.materialCount > MARIO_SKIN_PACK_MAX_MATERIALS || pack.batchCount == 0 ||
        pack.batchCount > MARIO_SKIN_PACK_MAX_BATCHES || pack.vertexCount == 0 ||
        pack.vertexCount > MARIO_SKIN_PACK_MAX_VERTICES || pack.triangleCount == 0 ||
        pack.triangleCount > MARIO_SKIN_PACK_MAX_TRIANGLES) {
        return false;
    }

    const uint8_t* cursor = data + MARIO_SKIN_PACK_HEADER_SIZE;
    const uint8_t* end = data + size;
    if (!MarioSkinPack_TakeSection(&cursor, end, pack.materialCount, MARIO_SKIN_PACK_MATERIAL_SIZE, &pack.materials) ||
        !MarioSkinPack_TakeSection(&cursor, end, pack.batchCount, MARIO_SKIN_PACK_BATCH_SIZE, &pack.batches) ||
        !MarioSkinPack_TakeSection(&cursor, end, pack.vertexCount, MARIO_SKIN_PACK_VERTEX_SIZE, &pack.vertices) ||
        !MarioSkinPack_TakeSection(&cursor, end, pack.triangleCount, MARIO_SKIN_PACK_TRIANGLE_SIZE, &pack.triangles)) {
        return false;
    }

    for (uint32_t index = 0; index < pack.materialCount; ++index) {
        const MarioSkinMaterial material = MarioSkin_GetMaterial(&pack, index);
        if (material.width == 0 && material.height == 0) {
            continue;
        }
        if (!MarioSkinPack_IsTextureSize(material.width) || !MarioSkinPack_IsTextureSize(material.height)) {
            return false;
        }
        const size_t textureSize = (size_t)material.width * material.height * 4;
        if (!MarioSkinPack_TakeSection(&cursor, end, 1, textureSize, &pack.materialPixels[index])) {
            return false;
        }
    }
    if (cursor != end) {
        return false;
    }

    uint32_t nextVertex = 0;
    uint32_t nextTriangle = 0;
    uint32_t previousMaterial = 0;
    for (uint32_t index = 0; index < pack.batchCount; ++index) {
        const MarioSkinBatch batch = MarioSkin_GetBatch(&pack, index);
        if (batch.materialIndex >= pack.materialCount || batch.materialIndex < previousMaterial ||
            batch.vertexOffset != nextVertex || batch.triangleOffset != nextTriangle || batch.vertexCount == 0 ||
            batch.vertexCount > MARIO_SKIN_PACK_MAX_BATCH_VERTICES ||
            batch.vertexCount > pack.vertexCount - nextVertex || batch.triangleCount == 0 ||
            batch.triangleCount > MARIO_SKIN_PACK_MAX_BATCH_TRIANGLES ||
            batch.triangleCount > pack.triangleCount - nextTriangle) {
            return false;
        }

        uint8_t previousJoint = 0;
        for (uint32_t vertex = 0; vertex < batch.vertexCount; ++vertex) {
            const uint8_t joint = MarioSkin_GetVertex(&pack, nextVertex + vertex).joint;
            if (joint >= MARIO_SKIN_PACK_JOINT_COUNT || joint < previousJoint) {
                return false;
            }
            previousJoint = joint;
        }
        for (uint32_t triangle = 0; triangle < batch.triangleCount; ++triangle) {
            const MarioSkinTriangle face = MarioSkin_GetTriangle(&pack, nextTriangle + triangle);
            if (face.index[0] >= batch.vertexCount || face.index[1] >= batch.vertexCount ||
                face.index[2] >= batch.vertexCount) {
                return false;
            }
        }

        nextVertex += batch.vertexCount;
        nextTriangle += batch.triangleCount;
        previousMaterial = batch.materialIndex;
    }
    if (nextVertex != pack.vertexCount || nextTriangle != pack.triangleCount) {
        return false;
    }

    *out = pack;
    return true;
}

#endif
