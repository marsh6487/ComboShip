#include "banjo_rom.h"
#include "bk_assets.h"
#include "bk_mesh.h"
#include "BanjoMaskGiMesh.inc"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    ASSET_TABLE = 0x5E90,
    META_START = ASSET_TABLE + 8,
    DATA_START = META_START + 4 * 8,
    GEO_OFFSET = 0x20,
    GFX_OFFSET = 0x30,
    VERTEX_OFFSET = 0x60,
    TEXTURE_OFFSET = 0xB0,
    MODEL_SIZE = TEXTURE_OFFSET + 8 + 16 + 32,
    PACKED_SIZE = 15,
    CLIP_SIZE = 20,
};

FILE* Nei_OpenCrossoverFile(const char* path) {
    return fopen(path, "rb");
}

static void Put16(uint8_t* out, uint16_t value) {
    out[0] = value >> 8;
    out[1] = value;
}

static void Put32(uint8_t* out, uint32_t value) {
    Put16(out, value >> 16);
    Put16(out + 2, value);
}

static void PutCommand(uint8_t* out, uint32_t op, uint32_t payload) {
    Put32(out, op);
    Put32(out + 4, payload);
}

static void BuildModel(uint8_t* out) {
    Put32(out + 4, GEO_OFFSET);
    Put16(out + 8, TEXTURE_OFFSET);
    Put32(out + 12, GFX_OFFSET);
    Put32(out + 16, VERTEX_OFFSET);
    Put32(out + GEO_OFFSET, 3); // GEO_LOAD_DL

    Put32(out + GFX_OFFSET, 5);
    uint8_t* gfx = out + GFX_OFFSET + 8;
    PutCommand(gfx, 0xFD000000, 0x02000000);      // Set texture image.
    PutCommand(gfx + 8, 0xBB000001, 0xFFFFFFFF);  // Enable texturing.
    PutCommand(gfx + 16, 0x04000C00, 0x01000000); // Load three vertices.
    PutCommand(gfx + 24, 0xBF000000, 0x00000204); // Draw the triangle.
    PutCommand(gfx + 32, 0xB8000000, 0);          // End display list.

    uint8_t* vertices = out + VERTEX_OFFSET + 0x18;
    Put16(vertices + 16, 12);
    Put16(vertices + 34, 12);
    vertices[12] = 200;

    uint8_t* textures = out + TEXTURE_OFFSET;
    Put16(textures + 4, 1);
    Put16(textures + 12, 4); // RGBA16
    textures[16] = 4;
    textures[17] = 4;
    Put16(textures + 24, 0xF801);
}

static void BuildFixture(uint8_t* rom) {
    static const uint8_t packed[] = { 0x11, 0x72, 0, 0, 0, 4, 0x01, 4, 0, 0xFB, 0xFF, 'm', 'e', 's', 'h' };
    Put32(rom + ASSET_TABLE, 4);
    Put32(rom + META_START + 8, MODEL_SIZE);
    Put16(rom + META_START + 12, 1);
    Put32(rom + META_START + 16, MODEL_SIZE + PACKED_SIZE);
    Put32(rom + META_START + 24, MODEL_SIZE + PACKED_SIZE + CLIP_SIZE);
    BuildModel(rom + DATA_START);
    memcpy(rom + DATA_START + MODEL_SIZE, packed, sizeof(packed));

    uint8_t* animation = rom + DATA_START + MODEL_SIZE + PACKED_SIZE;
    Put16(animation + 2, 10);
    Put16(animation + 4, 1);
    Put16(animation + 8, 6);  // Bone zero, X translation.
    Put16(animation + 10, 2);
    Put16(animation + 16, 10);
    Put16(animation + 18, 8 * 64);
}

static void TestAssets(void) {
    uint8_t rom[DATA_START + MODEL_SIZE + PACKED_SIZE + CLIP_SIZE] = { 0 };
    BuildFixture(rom);
    BkAssets_SetRom(rom, sizeof(rom));

    uint32_t size;
    uint8_t* asset = BkAssets_Load(1, &size);
    assert(asset != NULL && size == 4 && memcmp(asset, "mesh", size) == 0);
    free(asset);

    BkModel model;
    assert(BkModel_Load(&model, 0));
    assert(model.textureCount == 1);
    assert(model.textures[0].format == BK_TEXTURE_RGBA16);
    assert(model.textures[0].pixels[0] == 0xF8 && model.textures[0].pixels[1] == 1);
    const int16_t selectors[BK_SELECTOR_COUNT] = { 0 };
    BkMesh mesh = { 0 };
    BkMesh_Build(&mesh, &model, NULL, selectors);
    assert(mesh.triangleCount == 1 && mesh.materialCount == 1 && mesh.materials[0].texture == 0);
    assert(mesh.triangles[0].corners[0].color[0] == 200);
    assert(mesh.triangles[0].corners[1].position[0] == 12.0f);
    assert(mesh.triangles[0].corners[2].position[1] == 12.0f);
    BkTriangle* original = mesh.triangles;
    assert(!BanjoMask_BuildGiMesh(&mesh, &model));
    assert(mesh.triangles == original && mesh.triangleCount == 1);
    BkMesh_Free(&mesh);
    BkModel_Free(&model);

    BkAnimation animation;
    BkBoneChannels channels[BK_BONE_MAX];
    assert(BkAnimation_Load(&animation, 2));
    BkAnimation_Sample(&animation, 5.0f, channels);
    assert(channels[0].values[6] == 4.0f && channels[0].values[3] == 1.0f);
    BkAnimation_Free(&animation);

    assert(BkAssets_Load(3, &size) == NULL && size == 0); // Terminal offset.
    Put32(rom + META_START + 24, 1);
    assert(BkAssets_Load(2, &size) == NULL && size == 0); // Reversed range.
    BkAssets_SetRom(rom, ASSET_TABLE);
    assert(BkAssets_Load(0, &size) == NULL && size == 0); // Truncated table.
    BkAssets_SetRom(NULL, 0);
}

static void TestMaskGi(const BkModel* model) {
    BkMesh mask = { 0 };
    assert(BanjoMask_BuildGiMesh(&mask, model));
    assert(mask.triangleCount == 861 && mask.materialCount == 7);
    const BkVertex* eye = &mask.triangles[0].corners[0];
    assert(mask.materials[mask.triangles[0].material].texture == 18);
    assert(fabsf(eye->position[0] - (-.68f)) < .0001f && fabsf(eye->position[2] - 2.441f) < .0001f);
    assert(eye->uv[0] == 14.78125f && eye->uv[1] == 15.203125f && eye->color[0] == 255);

    float minimum[] = { INFINITY, INFINITY, INFINITY }, maximum[] = { -INFINITY, -INFINITY, -INFINITY };
    unsigned textures[24] = { 0 };
    for (uint32_t i = 0; i < mask.triangleCount; ++i) {
        const BkTriangle* triangle = &mask.triangles[i];
        assert(triangle->material < mask.materialCount);
        const int16_t texture = mask.materials[triangle->material].texture;
        if (texture != BK_NO_TEXTURE) {
            assert(i < 257 && texture >= 0 && texture < 24);
            ++textures[texture];
        }
        for (unsigned corner = 0; corner < 3; ++corner) {
            const BkVertex* vertex = &triangle->corners[corner];
            for (unsigned axis = 0; axis < 3; ++axis) {
                assert(isfinite(vertex->position[axis]));
                minimum[axis] = fminf(minimum[axis], vertex->position[axis]);
                maximum[axis] = fmaxf(maximum[axis], vertex->position[axis]);
            }
            assert(vertex->color[3] == 255);
            if (i < 257) {
                const float x = vertex->position[0] / .68f;
                const float y = vertex->position[1] / .68f + 103.7f;
                assert(vertex->position[2] >= -5.6001f && y - .24f * fabsf(x) >= 85.1999f);
            } else {
                assert(triangle->material == 6 && vertex->uv[0] == 0.0f && vertex->uv[1] == 0.0f);
            }
        }
    }
    for (unsigned i = 0; i < 24; ++i) {
        const unsigned expected = i == 18 ? 17 : i == 4 ? 5 : i == 9 ? 2 : 0;
        assert(textures[i] == expected);
    }
    const float expectedMin[] = { -12.1125f, -12.58f, -16.6209f }, expectedMax[] = { 12.1125f, 12.444f, 15.341f };
    for (unsigned axis = 0; axis < 3; ++axis) {
        assert(fabsf(minimum[axis] - expectedMin[axis]) < .001f);
        assert(fabsf(maximum[axis] - expectedMax[axis]) < .001f);
    }
    BkModel invalid = *model;
    invalid.geoOffset = model->size;
    assert(!BanjoMask_BuildGiMesh(&mask, &invalid));
    assert(mask.triangleCount == 861);
    BkMesh_Free(&mask);
    puts("  Mask GI: approved face bounds, native eye and tongue materials, and 604 rim/lining/strap triangles");
}

static void TestUserRom(const char* path) {
    assert(BanjoRom_Load(path));
    assert(BanjoRom_Get() != NULL);
    BkModel model;
    assert(BkModel_Load(&model, 0x34E));
    assert(model.boneCount && model.textureCount);
    printf("Banjo model 0x34E: %u bones, %u textures\n", model.boneCount, model.textureCount);
    TestMaskGi(&model);

    static const uint16_t ids[] = { 0x6F, 0x03, 0x0C, 0x08, 0x39, 0x57, 0xB0 };
    BkMesh mesh = { 0 };
    BkBoneChannels channels[BK_BONE_MAX];
    BkMatrix bones[BK_BONE_MAX];
    for (size_t index = 0; index < sizeof(ids) / sizeof(ids[0]); ++index) {
        BkAnimation clip;
        assert(BkAnimation_Load(&clip, ids[index]) && clip.lastFrame > clip.firstFrame);
        printf("  Clip 0x%02X, frames %d to %d, triangles:", ids[index], clip.firstFrame, clip.lastFrame);
        for (int sample = 0; sample <= 2; ++sample) {
            int16_t selectors[BK_SELECTOR_COUNT] = { 0 };
            selectors[1] = selectors[9] = selectors[12] = selectors[15] = index == 0;
            for (size_t part = 0x12; part <= 0x29; ++part) {
                selectors[part] = (part >= 0x1A && part <= 0x21 && sample == 2) ? 8 : 1;
            }
            const float frame = clip.firstFrame + (clip.lastFrame - clip.firstFrame) * sample / 2.0f;
            BkAnimation_Sample(&clip, frame, channels);
            BkModel_ComputeBoneMatrices(&model, channels, bones);
            BkMesh_Build(&mesh, &model, bones, selectors);
            assert(mesh.triangleCount > 0 && mesh.materialCount > 0);
            for (uint32_t triangle = 0; triangle < mesh.triangleCount; ++triangle) {
                const BkTriangle* face = &mesh.triangles[triangle];
                assert(face->material < mesh.materialCount);
                for (int corner = 0; corner < 3; ++corner) {
                    for (int axis = 0; axis < 3; ++axis) {
                        assert(isfinite(face->corners[corner].position[axis]));
                    }
                }
            }
            printf(" %u", mesh.triangleCount);
        }
        puts("");
        BkAnimation_Free(&clip);
    }
    BkMesh_Free(&mesh);
    BkModel_Free(&model);
}

int main(int argc, char** argv) {
    assert(argc > 1);
    assert(!BanjoRom_Load(NULL) && !BanjoRom_Load(""));
    // Missing, short, oversized and full-sized dumps with a mismatched checksum.
    const char* userRom = NULL;
    for (int index = 1; index < argc; ++index) {
        if (strcmp(argv[index], "--rom") == 0) {
            assert(index + 1 < argc);
            userRom = argv[++index];
            continue;
        }
        assert(!BanjoRom_Load(argv[index]));
        assert(BanjoRom_Get() == NULL);
    }
    TestAssets();
    if (userRom != NULL) {
        TestUserRom(userRom);
    }
    puts("Banjo ROM and decoder checks passed");
    return 0;
}
