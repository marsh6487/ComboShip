#include "../../combo/gameplay/MarioSkinPack.h"

#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    MATERIALS = MARIO_SKIN_PACK_HEADER_SIZE,
    BATCHES = MATERIALS + 2 * MARIO_SKIN_PACK_MATERIAL_SIZE,
    VERTICES = BATCHES + 2 * MARIO_SKIN_PACK_BATCH_SIZE,
    TRIANGLES = VERTICES + 6 * MARIO_SKIN_PACK_VERTEX_SIZE,
    PIXELS = TRIANGLES + 2 * MARIO_SKIN_PACK_TRIANGLE_SIZE,
    PACK_SIZE = PIXELS + 2 * 2 * 4,
};

static void WriteU16(uint8_t *bytes, uint16_t value) {
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static void WriteU32(uint8_t *bytes, uint32_t value) {
    WriteU16(bytes, (uint16_t)value);
    WriteU16(bytes + 2, (uint16_t)(value >> 16));
}

static void BuildPack(uint8_t *data) {
    memcpy(data, "MSKN", 4);
    WriteU32(data + 4, 1);
    WriteU32(data + 8, 2);
    WriteU32(data + 12, 2);
    WriteU32(data + 16, 6);
    WriteU32(data + 20, 2);
    WriteU32(data + MATERIALS + MARIO_SKIN_PACK_MATERIAL_SIZE, 2);
    WriteU32(data + MATERIALS + MARIO_SKIN_PACK_MATERIAL_SIZE + 4, 2);

    for (uint32_t index = 0; index < 2; ++index) {
        uint8_t *batch = data + BATCHES + index * MARIO_SKIN_PACK_BATCH_SIZE;
        WriteU32(batch, index);
        WriteU32(batch + 4, index * 3);
        WriteU32(batch + 8, index);
        WriteU16(batch + 12, 3);
        WriteU16(batch + 14, 1);
    }

    uint8_t *vertex = data + VERTICES;
    WriteU16(vertex, (uint16_t)INT16_MIN);
    WriteU16(vertex + 2, (uint16_t)-1);
    WriteU16(vertex + 4, INT16_MAX);
    WriteU16(vertex + 6, (uint16_t)-512);
    WriteU16(vertex + 8, 1024);
    vertex[11] = 8;
    vertex[12] = 16;
    vertex[13] = 32;
    data[VERTICES + 2 * MARIO_SKIN_PACK_VERTEX_SIZE + 10] = 19;
    data[VERTICES + 5 * MARIO_SKIN_PACK_VERTEX_SIZE + 10] = 4;

    const uint8_t faces[] = {0, 1, 2, 2, 0, 1};
    memcpy(data + TRIANGLES, faces, sizeof(faces));
    for (uint8_t index = 0; index < 16; ++index) {
        data[PIXELS + index] = index;
    }
}

static void ExpectRejection(const uint8_t *data, size_t size, const MarioSkinPack *previous) {
    MarioSkinPack result = *previous;
    uint8_t before[sizeof(result)];
    memcpy(before, &result, sizeof(before));
    assert(!MarioSkin_ParsePack(data, size, &result));
    assert(memcmp(before, &result, sizeof(before)) == 0);
}

static void CheckAccessors(const uint8_t *data, const MarioSkinPack *pack) {
    assert(pack->materialCount == 2 && pack->batchCount == 2 && pack->vertexCount == 6 && pack->triangleCount == 2);

    const MarioSkinMaterial solid = MarioSkin_GetMaterial(pack, 0);
    const MarioSkinMaterial textured = MarioSkin_GetMaterial(pack, 1);
    assert(solid.width == 0 && solid.height == 0 && solid.pixels == NULL);
    assert(textured.width == 2 && textured.height == 2 && textured.pixels == data + PIXELS);
    assert(textured.pixels[15] == 15);

    const MarioSkinBatch batch = MarioSkin_GetBatch(pack, 1);
    assert(batch.materialIndex == 1 && batch.vertexOffset == 3 && batch.triangleOffset == 1 && batch.vertexCount == 3 &&
           batch.triangleCount == 1);

    const MarioSkinVertex vertex = MarioSkin_GetVertex(pack, 0);
    assert(vertex.x == INT16_MIN && vertex.y == -1 && vertex.z == INT16_MAX && vertex.s == -512 && vertex.t == 1024);
    assert(vertex.joint == 0 && vertex.red == 8 && vertex.green == 16 && vertex.blue == 32);
    assert(MarioSkin_GetVertex(pack, 2).joint == 19 && MarioSkin_GetVertex(pack, 5).joint == 4);

    const MarioSkinTriangle triangle = MarioSkin_GetTriangle(pack, 1);
    assert(triangle.index[0] == 2 && triangle.index[1] == 0 && triangle.index[2] == 1);
}

static void CheckCorruption(const uint8_t *data, const MarioSkinPack *pack) {
    for (size_t size = 0; size < PACK_SIZE; ++size) {
        ExpectRejection(data, size, pack);
    }
    ExpectRejection(data, PACK_SIZE + 1, pack);
    ExpectRejection(data, (size_t)MARIO_SKIN_PACK_MAX_BYTES + 1, pack);
    ExpectRejection(NULL, PACK_SIZE, pack);
    assert(!MarioSkin_ParsePack(data, PACK_SIZE, NULL));

    const struct {
        size_t offset;
        uint32_t replacement;
    } corruptU32[] = {
        {0, 0},
        {4, 2},
        {8, 0},
        {8, MARIO_SKIN_PACK_MAX_MATERIALS + 1},
        {12, 0},
        {12, MARIO_SKIN_PACK_MAX_BATCHES + 1},
        {16, 0},
        {16, MARIO_SKIN_PACK_MAX_VERTICES + 1},
        {20, 0},
        {20, MARIO_SKIN_PACK_MAX_TRIANGLES + 1},
        {MATERIALS, 2},
        {MATERIALS + MARIO_SKIN_PACK_MATERIAL_SIZE, 3},
        {MATERIALS + MARIO_SKIN_PACK_MATERIAL_SIZE + 4, MARIO_SKIN_PACK_MAX_TEXTURE_SIZE * 2},
        {BATCHES, 2},
        {BATCHES + 4, UINT32_MAX},
        {BATCHES + MARIO_SKIN_PACK_BATCH_SIZE + 4, 2},
        {BATCHES + MARIO_SKIN_PACK_BATCH_SIZE + 8, 2},
    };
    uint8_t bad[PACK_SIZE];
    for (size_t index = 0; index < sizeof(corruptU32) / sizeof(corruptU32[0]); ++index) {
        memcpy(bad, data, sizeof(bad));
        WriteU32(bad + corruptU32[index].offset, corruptU32[index].replacement);
        ExpectRejection(bad, sizeof(bad), pack);
    }

    const struct {
        size_t offset;
        uint16_t replacement;
    } corruptU16[] = {
        {BATCHES + 12, 0},
        {BATCHES + 12, MARIO_SKIN_PACK_MAX_BATCH_VERTICES + 1},
        {BATCHES + 14, 0},
        {BATCHES + 14, MARIO_SKIN_PACK_MAX_BATCH_TRIANGLES + 1},
        {BATCHES + MARIO_SKIN_PACK_BATCH_SIZE + 12, 4},
        {BATCHES + MARIO_SKIN_PACK_BATCH_SIZE + 14, 2},
    };
    for (size_t index = 0; index < sizeof(corruptU16) / sizeof(corruptU16[0]); ++index) {
        memcpy(bad, data, sizeof(bad));
        WriteU16(bad + corruptU16[index].offset, corruptU16[index].replacement);
        ExpectRejection(bad, sizeof(bad), pack);
    }

    memcpy(bad, data, sizeof(bad));
    WriteU32(bad + BATCHES, 1);
    WriteU32(bad + BATCHES + MARIO_SKIN_PACK_BATCH_SIZE, 0);
    ExpectRejection(bad, sizeof(bad), pack);

    memcpy(bad, data, sizeof(bad));
    bad[VERTICES + 10] = MARIO_SKIN_PACK_JOINT_COUNT;
    ExpectRejection(bad, sizeof(bad), pack);
    bad[VERTICES + 10] = 1;
    ExpectRejection(bad, sizeof(bad), pack);

    memcpy(bad, data, sizeof(bad));
    bad[TRIANGLES + 2] = 3;
    ExpectRejection(bad, sizeof(bad), pack);

    memcpy(bad, data, sizeof(bad));
    WriteU16(bad + BATCHES + MARIO_SKIN_PACK_BATCH_SIZE + 12, 2);
    bad[TRIANGLES + MARIO_SKIN_PACK_TRIANGLE_SIZE] = 0;
    ExpectRejection(bad, sizeof(bad), pack);
}

static void CheckPackedAsset(const char *path) {
    FILE *file = fopen(path, "rb");
    assert(file != NULL);
    uint8_t *bytes = (uint8_t *)malloc((size_t)MARIO_SKIN_PACK_MAX_BYTES + 1);
    assert(bytes != NULL);
    const size_t size = fread(bytes, 1, (size_t)MARIO_SKIN_PACK_MAX_BYTES + 1, file);
    assert(!ferror(file));
    fclose(file);

    MarioSkinPack pack;
    assert(MarioSkin_ParsePack(bytes, size, &pack));
    printf("Asset pack: %" PRIu32 " materials, %" PRIu32 " batches, %" PRIu32 " vertices, %" PRIu32 " triangles\n",
           pack.materialCount, pack.batchCount, pack.vertexCount, pack.triangleCount);
    free(bytes);
}

int main(int argc, char **argv) {
    _Alignas(uint32_t) uint8_t storage[PACK_SIZE + 2] = {0};
    uint8_t *data = storage + 1;
    BuildPack(data);

    MarioSkinPack pack;
    assert(MarioSkin_ParsePack(data, PACK_SIZE, &pack));
    CheckAccessors(data, &pack);
    CheckCorruption(data, &pack);
    puts("Mario skin pack tests passed");

    if (argc > 1) {
        CheckPackedAsset(argv[1]);
    }
    return 0;
}
