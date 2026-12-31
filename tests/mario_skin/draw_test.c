#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libultraship/libultra.h>

typedef struct TwoHeadGfxArena {
    Gfx *p;
    Gfx *d;
} TwoHeadGfxArena;

typedef struct GraphicsContext {
    TwoHeadGfxArena polyOpa;
    TwoHeadGfxArena polyXlu;
} GraphicsContext;

typedef struct PlayState {
    struct {
        GraphicsContext *gfxCtx;
    } state;
} PlayState;

typedef struct Vec3f {
    float x, y, z;
} Vec3f;

#include "macros.h"

#define SM64_LIB_FN
#include "expansions/sm64/libsm64.h"

static uintptr_t gSegments[16];
static unsigned sArenaAllocations;
static unsigned sArchiveLookups;
static unsigned sArchiveOpens;
static const char *sArchivePath;

static void *Graph_Alloc(GraphicsContext *context, size_t size) {
    ++sArenaAllocations;
    context->polyOpa.d = (Gfx *)((uint8_t *)context->polyOpa.d - size);
    return context->polyOpa.d;
}

void guMtxF2L(float mf[4][4], Mtx *matrix) {
    // Retain the floats so the fixture can check the submitted world transforms.
    memcpy(matrix, mf, 16 * sizeof(float));
}

const char *Nei_FindCrossoverAsset(const char *name) {
    assert(strcmp(name, "mario-skins/Render96_Mario_Mode.o2r") == 0);
    ++sArchiveLookups;
    return sArchivePath;
}

FILE *Nei_OpenCrossoverFile(const char *path) {
    ++sArchiveOpens;
    if (strcmp(path, "corrupt fixture") != 0) {
        return fopen(path, "rb");
    }
    FILE *file = tmpfile();
    assert(file != NULL);
    assert(fputs("truncated zip", file) >= 0);
    rewind(file);
    return file;
}

#include "../../combo/gameplay/MarioSkinRenderer.h"

static const CrossoverMeshPose *sRecordedPose;
static Mtx *sRecordedMatrices;
static float sRecordedHeadingX;
static float sRecordedHeadingZ;
static unsigned sRecordedCap;

void FrameInterpolation_RecordMarioSkin(const CrossoverMeshPose *pose, Mtx *destination, float matrices[][4][4],
                                        float headingX, float headingZ, unsigned heldCap) {
    const unsigned count = MARIO_SKIN_JOINT_COUNT + (heldCap != 0);
    assert(memcmp(matrices, destination, count * sizeof(Mtx)) == 0);
    sRecordedPose = pose;
    sRecordedMatrices = destination;
    sRecordedHeadingX = headingX;
    sRecordedHeadingZ = headingZ;
    sRecordedCap = heldCap;
}


enum {
    FIXTURE_CLIP_COUNT = 0xD1, // Covers the native animation bank through Wing takeoff.
    FIXTURE_CLIP_OFFSET = MARIO_SKIN_BANK_HEADER_SIZE + FIXTURE_CLIP_COUNT * MARIO_SKIN_BANK_ENTRY_SIZE,
    FIXTURE_VALUES_OFFSET = MARIO_SKIN_CLIP_HEADER_SIZE + MARIO_SKIN_CHANNEL_COUNT * 4,
    FIXTURE_CLIP_LENGTH = FIXTURE_VALUES_OFFSET + 6,
};

static uint8_t sRom[MARIO_SKIN_ROM_SIZE];

static void StoreU32(uint8_t *destination, uint32_t value) {
    destination[0] = value >> 24;
    destination[1] = value >> 16;
    destination[2] = value >> 8;
    destination[3] = value;
}

static void BuildSyntheticAnimation(void) {
    uint8_t *bank = sRom + MARIO_SKIN_ANIMATION_BANK;
    StoreU32(bank, FIXTURE_CLIP_COUNT);
    for (int i = 0; i < FIXTURE_CLIP_COUNT; ++i) {
        uint8_t *entry = bank + MARIO_SKIN_BANK_HEADER_SIZE + i * MARIO_SKIN_BANK_ENTRY_SIZE;
        StoreU32(entry, FIXTURE_CLIP_OFFSET);
        StoreU32(entry + 4, FIXTURE_CLIP_LENGTH);
    }
    uint8_t *clip = bank + FIXTURE_CLIP_OFFSET;
    StoreU32(clip + 12, FIXTURE_VALUES_OFFSET);
    StoreU32(clip + 16, MARIO_SKIN_CLIP_HEADER_SIZE);
    StoreU32(clip + 20, FIXTURE_CLIP_LENGTH);
    for (int i = 0; i < MARIO_SKIN_CHANNEL_COUNT; ++i) {
        clip[MARIO_SKIN_CLIP_HEADER_SIZE + 4 * i + 1] = 1;
    }
    clip[FIXTURE_VALUES_OFFSET + 3] = 24;
    clip[FIXTURE_VALUES_OFFSET + 4] = 0x40; // 90 degrees as a binary angle.
}

static void CheckDisplayList(MarioSkinVariant variant, uint32_t expectedTriangles, uint32_t jointCount) {
    const char *name = sMarioSkinEntries[variant];
    const unsigned opens = sArchiveOpens;
    size_t size = 0;
    uint8_t *bytes = MarioSkin_ReadArchive(sArchivePath, name, &size, false);
    sArchiveOpens = opens; // The reference read is outside the renderer cache.
    MarioSkinPack mesh;
    assert(MarioSkin_ParsePack(bytes, size, &mesh));
    assert(mesh.triangleCount == expectedTriangles);

    struct {
        const Vtx *vertex;
        uint32_t joint;
    } slots[64] = {0};
    uint32_t joint = UINT32_MAX;
    uint32_t triangles = 0;
    uint32_t matrixLoads = 0;
    uint32_t vertexLoads = 0;
    uint32_t vertices = 0;
    uint32_t textures = 0;
    const uint8_t *pixels = NULL;
    const uint8_t *checkedPixels = NULL;
    uint32_t material = UINT32_MAX;
    uint32_t batch = 0;
    size_t count = 0;
    const Gfx *list = sMarioSkinGeometry[variant].displayList;
    assert(list != NULL);
    for (const Gfx *command = list; command->words.w0 >> 24 != G_ENDDL; ++command) {
        assert(++count < 20000);
        unsigned faces = 0;
        switch (command->words.w0 >> 24) {
        case G_MTX: {
            assert(command->words.w1 >> 24 == MARIO_SKIN_MATRIX_SEGMENT);
            assert((command->words.w1 & 0x00FFFFFEu) % sizeof(Mtx) == 0);
            assert(command->words.w1 & 1);
            uint32_t nextJoint = (command->words.w1 & 0x00FFFFFEu) / sizeof(Mtx);
            assert(nextJoint < jointCount && nextJoint != joint);
            joint = nextJoint;
            ++matrixLoads;
            break;
        }
        case G_VTX: {
            const uint32_t length = (command->words.w0 >> 12) & 0xFF;
            const uint32_t end = (command->words.w0 >> 1) & 0x7F;
            assert(length != 0 && length <= end && end <= sizeof(slots) / sizeof(slots[0]));
            assert(joint < jointCount);
            const Vtx *vertex = (const Vtx *)command->words.w1;
            for (uint32_t slot = end - length; slot < end; ++slot) {
                slots[slot].vertex = vertex++;
                slots[slot].joint = joint;
            }
            ++vertexLoads;
            vertices += length;
            break;
        }
        case G_TEXTURE:
            if ((command->words.w0 & 0xFE) == 0) {
                pixels = NULL;
            }
            break;
        case G_SETTIMG:
            if (command->words.w1 == ((MARIO_SKIN_EYE_SEGMENT << 24) | 1)) {
                assert(sMarioSkinGeometry[variant].usesEyeFrames);
                pixels = sMarioSkinEyes.frames[MARIO_SKIN_EYES_OPEN];
            } else {
                assert((command->words.w1 & 7) == 0);
                pixels = (const uint8_t *)command->words.w1;
            }
            ++textures;
            break;
        case G_TRI1:
            faces = 1;
            break;
        case G_TRI2:
            faces = 2;
            break;
        }
        for (unsigned face = 0; face < faces; ++face) {
            assert(batch < mesh.batchCount);
            const MarioSkinBatch source = MarioSkin_GetBatch(&mesh, batch);
            if (source.materialIndex != material || pixels != checkedPixels) {
                material = source.materialIndex;
                checkedPixels = pixels;
                const MarioSkinMaterial expected = MarioSkin_GetMaterial(&mesh, material);
                assert((pixels == NULL) == (expected.pixels == NULL));
                if (pixels != NULL) {
                    assert(memcmp(pixels, expected.pixels, (size_t)expected.width * expected.height * 4) == 0);
                }
            }
            const MarioSkinTriangle triangle = MarioSkin_GetTriangle(&mesh, triangles);
            const uint32_t commandWord = face == 0 ? command->words.w0 : command->words.w1;
            for (int corner = 0; corner < 3; ++corner) {
                const uint32_t index = (commandWord >> (17 - corner * 8)) & 0x7F;
                assert(index < sizeof(slots) / sizeof(slots[0]) && slots[index].vertex != NULL);
                const Vtx_t *actual = &slots[index].vertex->v;
                const MarioSkinVertex expected = MarioSkin_GetVertex(&mesh, source.vertexOffset + triangle.index[corner]);
                assert(slots[index].joint == expected.joint);
                assert(actual->ob[0] == expected.x && actual->ob[1] == expected.y && actual->ob[2] == expected.z);
                assert(actual->tc[0] == expected.s && actual->tc[1] == expected.t);
                assert(actual->cn[0] == expected.red && actual->cn[1] == expected.green && actual->cn[2] == expected.blue &&
                       actual->cn[3] == 255);
            }
            if (++triangles == source.triangleOffset + source.triangleCount) {
                ++batch;
            }
        }
    }
    assert(batch == mesh.batchCount && triangles == expectedTriangles && textures != 0 && matrixLoads != 0);
    assert(mesh.batchCount == 1 || vertices < mesh.vertexCount);
    printf("%s: %u triangles, %u textures, %u vertices, %u vertex loads, %u joint matrix loads, %zu commands\n",
           name, triangles, textures, vertices, vertexLoads, matrixLoads, count);
    free(bytes);
}

static void ResetCache(const char *archive) {
    for (size_t i = 0; i < MARIO_SKIN_VARIANT_COUNT; ++i) {
        free(sMarioSkinGeometry[i].displayList);
        free(sMarioSkinGeometry[i].vertices);
        free(sMarioSkinGeometry[i].pixels);
    }
    memset(sMarioSkinGeometry, 0, sizeof(sMarioSkinGeometry));
    if (sMarioSkinEyes.frames[0]) {
        free((void *)(sMarioSkinEyes.frames[0] - 16));
    }
    sMarioSkinEyes = (MarioSkinEyes){0};
    sMarioSkinEyesChecked = false;
    sMarioSkinArchiveMissing = false;
    sArchivePath = archive;
    sArchiveLookups = 0;
    sArchiveOpens = 0;
    sArenaAllocations = 0;
}

static void CheckFrameCommands(const Gfx *start, const Gfx *end, MarioSkinVariant variant, bool vanish) {
    assert(end > start && end - start <= MARIO_SKIN_DRAW_COMMANDS + 2 * sMarioSkinGeometry[variant].usesEyeFrames);
    uint32_t renderMode = vanish ? G_RM_AA_ZB_XLU_SURF | G_RM_AA_ZB_XLU_SURF2 : G_RM_AA_ZB_OPA_SURF | G_RM_AA_ZB_OPA_SURF2;
    bool foundMode = false;
    bool foundList = false;
    unsigned primColors = 0;
    for (const Gfx *command = start; command < end; ++command) {
        switch (command->words.w0 >> 24) {
        case G_SETOTHERMODE_L:
            foundMode |= command->words.w1 == renderMode;
            break;
        case G_DL:
            assert(command->words.w1 == (uintptr_t)sMarioSkinGeometry[variant].displayList);
            foundList = true;
            break;
        case G_SETPRIMCOLOR:
            assert((command->words.w1 & 255) == (vanish && primColors == 0 ? 100 : 255));
            ++primColors;
            break;
        }
    }
    assert(foundMode && foundList && primColors == (vanish ? 2u : 1u));
}

static void CheckBlink(PlayState *play, GraphicsContext empty, const Vec3f *origin) {
    const struct SM64MarioState state = {.action = MARIO_SKIN_ACT_IDLE};
    const MarioSkinEyeFrame frames[] = {
        MARIO_SKIN_EYES_OPEN, MARIO_SKIN_EYES_HALF_OPEN, MARIO_SKIN_EYES_CLOSED, MARIO_SKIN_EYES_CLOSED,
        MARIO_SKIN_EYES_HALF_OPEN, MARIO_SKIN_EYES_OPEN,
    };
    const MarioSkinGeometry body = sMarioSkinGeometry[MARIO_SKIN_REGULAR];
    const unsigned opens = sArchiveOpens;
    const unsigned allocations = sArenaAllocations;
    gSegments[MARIO_SKIN_EYE_SEGMENT] = 0x884400;
    for (unsigned i = 0; i < sizeof(frames) / sizeof(frames[0]); ++i) {
        const bool vanish = (i % 2) != 0;
        const MarioSkinAppearance appearance = {.capOnHead = true, .vanish = vanish, .eyes = MarioSkin_BlinkFrame(91 + i)};
        assert(appearance.eyes == frames[i]);
        GraphicsContext *context = play->state.gfxCtx;
        *context = empty;
        assert(MarioSkin_TryDraw(play, sRom, &state, origin, &appearance, NULL, NULL));
        const Gfx *start = vanish ? empty.polyXlu.p : empty.polyOpa.p;
        const Gfx *end = vanish ? context->polyXlu.p : context->polyOpa.p;
        bool drawn = false;
        unsigned bindings = 0;
        for (const Gfx *command = start; command < end; ++command) {
            if (command->words.w0 >> 24 == G_DL) {
                assert(command->words.w1 == (uintptr_t)body.displayList);
                assert(bindings == 1);
                drawn = true;
            }
            if (command->words.w0 == ((uint32_t)G_MOVEWORD << 24 | G_MW_SEGMENT << 16 | MARIO_SKIN_EYE_SEGMENT * 4)) {
                assert(bindings == (unsigned)drawn);
                assert(command->words.w1 == (drawn ? gSegments[MARIO_SKIN_EYE_SEGMENT] :
                                             (uintptr_t)sMarioSkinEyes.frames[appearance.eyes]));
                ++bindings;
            }
        }
        assert(drawn && bindings == 2 && sArchiveOpens == opens && sArenaAllocations == allocations + i + 1);
    }
    gSegments[MARIO_SKIN_EYE_SEGMENT] = 0;
}

static void CheckYawOnlyPoses(PlayState *play, GraphicsContext empty, const Vec3f *origin) {
    const struct {
        uint32_t action;
        int32_t animation;
        float yawSign;
    } frames[] = {
        {0x04000440, 0x72, 1.f}, // Running
        {0x00000443, 0xBC, 1.f}, // Skid into the reversal
        {0x00000443, 0xBD,
         1.f}, // Turn clip begins before the movement yaw changes
        {0x00000444, 0xBD, -1.f}, // Turn finishes with a graphics half-turn
        {0x04000440, 0xBD,
         -1.f}, // Action changes before the last turn pose is drawn
        {0x04000440, 0x72, 1.f}, // Running resumes with the new facing
        {0x04000445, 0x0F, 1.f}, // Brake when the stick is released
        {0x0C00023D, 0x10, 1.f}, // Finish the skid into idle
        {0x0C400201, 0x10, 1.f},
        {0x0400044A, 0x48, 1.f}, // Walk to a stop
        {0x0400044A, 0xC3, 1.f}, // Walk to a stop on a slippery floor

        {0x01000887, 0xBF, -1.f}, // Side flip in the air
        {0x04000473, 0xBF, -1.f}, // Land on the same frame as the airborne clip
        {0x04000473, 0xBE, -1.f}, // Side-flip landing
        {0x0C000233, 0xBE, -1.f}, // Come to a stop from the side flip
        {0x0C400201, 0xBE, -1.f}, // Last side-flip frame in idle
        {0x0C400201, 0xC5, 1.f},  // Return to the ordinary facing
        {0x03000886, 0xCB, 1.f},  // Wall kick
        {0x01000883, 0x04, 1.f},  // Backflip
        {0x0400047A, 0xC0, 1.f},  // Backflip landing
        {0x0800022F, 0xC0, 1.f},  // Backflip landing stop
        {0x03000888, 0x13, 1.f},  // Long jump
        {0x03000888, 0x14, 1.f},  // Slow long jump
        {0x00000479, 0x11, 1.f},  // Long-jump landing
        {0x0800023B, 0x11, 1.f},  // Long-jump landing stop

        {0x0C008221, 0x97, 1.f}, // Begin crouching
        {0x0C008220, 0x98, 1.f}, // Crouch
        {0x0C008222, 0x96, 1.f}, // Stand from crouching
        {0x0C008223, 0x9B, 1.f}, // Begin crawling
        {0x04008448, 0x99, 1.f}, // Crawl
        {0x0C008224, 0x9A, 1.f}, // Stop crawling
        {0x04808459, 0x97, 1.f}, // Crouch slide
        {0x0188088A, 0x88, 1.f}, // Dive
        {0x00880456, 0x88, 1.f}, // Dive slide
        {0x00000386, 0x5A, 1.f}, // Finish a dive
        {0x018008AA, 0x8C, 1.f}, // Slide kick
        {0x0080045A, 0x8C, 1.f}, // Land the slide kick
        {0x00840452, 0x91, 1.f}, // Butt slide
        {0x0C00023E, 0x8F, 1.f}, // Butt-slide stop
        {0x008008A9, 0x3C, 1.f}, // Begin ground pound
        {0x008008A9, 0x3D, 1.f}, // Ground pound
        {0x0080023C, 0x3A, 1.f}, // Ground-pound landing
        {0x018008AC, 0x4F, 1.f}, // Jump kick
        {0x0C400209, 0x7E, 1.f}, // Stand against a wall
        {0x010208B0, 0x02, 1.f}, // Air knockback
        {0x010208B2, 0x02, 1.f}, // Hard air knockback
        {0x010208B3, 0x02, 1.f},
        {0x00020460, 0x02, 1.f}, // Hard ground knockback
        {0x00020461, 0x02, 1.f},
        {0x00020464, 0x02, 1.f}, // Soft ground knockback
        {0x00020465, 0x02, 1.f},
        {0x00020449, 0x02, 1.f}, // Environmental burning action
        {0x010208B4, 0x02, 1.f},
        {0x010208B5, 0x02, 1.f},
        {0x0800034B, 0x33, 1.f}, // Grab a ledge
        {0x0000054F, 0x34, 1.f}, // Climb a ledge
        {0x08100340, 0x0D, 1.f}, // Hang on a pole
        {0x00100343, 0x05, 1.f}, // Climb a pole
        {0x0C400202, 0x81, 1.f}, // Begin sleeping
        {0x0C000203, 0x85, 1.f}, // Sleep
        {0x0C000204, 0xC8, 1.f}, // Wake
        {0x08000207, 0x3F, 1.f}, // Idle with a carried item
        {0x00000442, 0x16, 1.f}, // Walk with a carried item
        {0x00000383, 0x6B, 1.f}, // Pick up an item
        {0x00000387, 0x6E, 1.f}, // Put down an item
        {0x80000588, 0x65, 1.f}, // Throw an item
        {0x8000058A, 0x65, 1.f}, // Throw Cappy
        {0x03000884, 0xC1, 1.f}, // Bounce from Cappy
        {0x00808441, 0x6F, 1.f}, // Roll
        {0x01000889, 0x4D, 1.f}, // Jump out of water
    };
    const MarioSkinAppearance appearance = {.capOnHead = true};
    const unsigned opens = sArchiveOpens;
    struct SM64MarioState state = {.faceAngle = 0.7f, .animFrame = -1};
    for (size_t i = 0; i < sizeof(frames) / sizeof(frames[0]); ++i) {
        *play->state.gfxCtx = empty;
        state.action = frames[i].action;
        state.animID = frames[i].animation;
        if (state.action == 0x0400044A || state.action == 0x04008448) {
            state.animFrame = -2;
        }
        const bool drawn = MarioSkin_TryDraw(play, sRom, &state, origin, &appearance, NULL, NULL);
        if (!drawn) {
            fprintf(stderr, "Render96 did not draw action 0x%08X with animation 0x%02X\n",
                    (unsigned)state.action, (unsigned)state.animID);
        }
        assert(drawn);
        CheckFrameCommands(empty.polyOpa.p, play->state.gfxCtx->polyOpa.p, MARIO_SKIN_REGULAR, false);
        float root[4][4];
        memcpy(root, play->state.gfxCtx->polyOpa.d, sizeof(root));
        const float scale = frames[i].yawSign / 256.f;
        assert(fabsf(root[0][0] - scale * cosf(state.faceAngle)) < 1e-7f);
        assert(fabsf(root[0][2] + scale * sinf(state.faceAngle)) < 1e-7f);
        assert(root[3][0] == origin->x && root[3][1] == origin->y && root[3][2] == origin->z);
        state.animFrame = 0;
    }
    assert(sArchiveOpens == opens);
}

static void CheckCapAndWaterPoses(PlayState *play, GraphicsContext empty, const Vec3f *origin) {
    const MarioSkinAppearance wing = {.capOnHead = true, .wing = true};
    const MarioSkinAppearance metal = {.capOnHead = true, .metal = true};
    const MarioSkinAppearance capless = {0};
    const struct {
        uint32_t action;
        int32_t animation;
        const MarioSkinAppearance *appearance;
        MarioSkinVariant variant;
    } frames[] = {
        {0x03000894, 0xD0, &wing, MARIO_SKIN_WING}, // Wing takeoff
        {0x03000894, 0x6F, &wing, MARIO_SKIN_WING}, // Takeoff spin
        {0x080042F0, 0xC4, &metal, MARIO_SKIN_METAL}, // Stand underwater
        {0x000044F2, 0x48, &metal, MARIO_SKIN_METAL}, // Walk underwater
        {0x000042F4, 0x56, &metal, MARIO_SKIN_METAL}, // Sink in Metal form
        {0x000042F6, 0x57, &metal, MARIO_SKIN_METAL}, // Land underwater
        {0x000044F8, 0x4D, &metal, MARIO_SKIN_METAL}, // Jump off the floor underwater
        {0x000044FA, 0x4E, &metal, MARIO_SKIN_METAL}, // Finish an underwater jump
        {0x8000058A, 0x65, &capless, MARIO_SKIN_CAPLESS}, // The cap has left Mario's head
    };
    GraphicsContext *context = play->state.gfxCtx;
    const unsigned opens = sArchiveOpens;
    struct SM64MarioState state = {.faceAngle = 0.7f};
    for (size_t i = 0; i < sizeof(frames) / sizeof(frames[0]); ++i) {
        *context = empty;
        state.action = frames[i].action;
        state.animID = frames[i].animation;
        assert(MarioSkin_TryDraw(play, sRom, &state, origin, frames[i].appearance, NULL, NULL));
        CheckFrameCommands(empty.polyOpa.p, context->polyOpa.p, frames[i].variant, false);
        assert(context->polyXlu.p == empty.polyXlu.p);
    }
    assert(sArchiveOpens == opens);
}

static void CheckStockRootPoses(PlayState *play, GraphicsContext empty, const Vec3f *origin) {
    // Give the sampled root a translation of +24 on X and the pelvis a 90-degree Z rotation.
    uint8_t *clip = sRom + MARIO_SKIN_ANIMATION_BANK + FIXTURE_CLIP_OFFSET;
    uint8_t *rootX = clip + MARIO_SKIN_CLIP_HEADER_SIZE;
    uint8_t *pelvisZ = clip + MARIO_SKIN_CLIP_HEADER_SIZE + 8 * 4;
    rootX[3] = 1;
    pelvisZ[3] = 2;

    // These are the first two triangles in libsm64's local pelvis display list.
    const float landmarks[6][3] = {
        {-9.f, 73.f, -34.f}, {-9.f, 73.f, 34.f}, {22.f, 82.f, -26.f},
        {73.f, 11.f, 0.f}, {55.f, -61.f, -36.f}, {44.f, -10.f, -92.f},
    };
    float positions[18];
    const struct SM64MarioGeometryBuffers stock = {.position = positions, .numTrianglesUsed = 2};
    for (size_t i = 0; i < sizeof(landmarks) / sizeof(landmarks[0]); ++i) {
        // Apply the fixture animation, the tilted stock basis and a graphics origin of (104, 192, 312).
        positions[3 * i] = 104.f - 0.25f * landmarks[i][2];
        positions[3 * i + 1] = 192.f + 0.3125f * (24.f - landmarks[i][1]);
        positions[3 * i + 2] = 312.f - 0.1875f * landmarks[i][0];
    }
    const float expected[2][4][4] = {
        {
            {0.f, 0.3125f / 64.f, 0.f},
            {0.f, 0.f, -0.1875f / 64.f},
            {-0.25f / 64.f, 0.f, 0.f},
            {origin->x + 1.f, origin->y - 0.125f, origin->z + 3.f, 1.f},
        },
        {
            {0.f, 0.f, -0.1875f / 64.f},
            {0.f, -0.3125f / 64.f, 0.f},
            {-0.25f / 64.f, 0.f, 0.f},
            {origin->x + 1.f, origin->y - 0.125f, origin->z + 3.f, 1.f},
        },
    };
    const MarioSkinAppearance regular = {.capOnHead = true};
    const MarioSkinAppearance wing = {.capOnHead = true, .wing = true};
    const struct {
        uint32_t action;
        int32_t animation;
        const MarioSkinAppearance *appearance;
        MarioSkinVariant variant;
        bool needsStock;
    } frames[] = {
        {0x10880899, 0x2A, &wing, MARIO_SKIN_WING, true}, // Sustained Wing flight
        {0x380022C0, 0xB2, &regular, MARIO_SKIN_REGULAR, true}, // Floating
        {0x300024D0, 0xAA, &regular, MARIO_SKIN_REGULAR, true}, // Swim stroke
        {0x300022C2, 0xAD, &regular, MARIO_SKIN_REGULAR, true}, // Swim glide
        {0x108008A4, 0x94, &regular, MARIO_SKIN_REGULAR, true}, // Twirl
        {0x18800238, 0x93, &regular, MARIO_SKIN_REGULAR, true}, // Twirl landing
        {0x0188088A, 0x88, &regular, MARIO_SKIN_REGULAR, false}, // Pitch into a dive
        {0x00880456, 0x88, &regular, MARIO_SKIN_REGULAR, false}, // Slide along a slope
        {0x04008448, 0x99, &regular, MARIO_SKIN_REGULAR, false}, // Crawl along a slope
        {0x0000054F, 0x34, &regular, MARIO_SKIN_REGULAR, false}, // Climb a ledge
        {0x00100343, 0x05, &regular, MARIO_SKIN_REGULAR, false}, // Climb a pole
    };
    GraphicsContext *context = play->state.gfxCtx;
    const unsigned opens = sArchiveOpens;
    struct SM64MarioState state = {.position = {100.f, 200.f, 300.f}, .faceAngle = 0.7f};
    for (size_t i = 0; i < sizeof(frames) / sizeof(frames[0]); ++i) {
        *context = empty;
        state.action = frames[i].action;
        state.animID = frames[i].animation;
        if (frames[i].needsStock) {
            const unsigned allocations = sArenaAllocations;
            assert(!MarioSkin_TryDraw(play, sRom, &state, origin, frames[i].appearance, NULL, NULL));
            const float lastCoordinate = positions[17];
            positions[17] += 16.f;
            assert(!MarioSkin_TryDraw(play, sRom, &state, origin, frames[i].appearance, &stock, NULL));
            positions[17] = lastCoordinate;
            assert(sArenaAllocations == allocations && context->polyOpa.p == empty.polyOpa.p &&
                   context->polyOpa.d == empty.polyOpa.d && context->polyXlu.p == empty.polyXlu.p);
        }
        assert(MarioSkin_TryDraw(play, sRom, &state, origin, frames[i].appearance, &stock, NULL));
        CheckFrameCommands(empty.polyOpa.p, context->polyOpa.p, frames[i].variant, false);
        float submitted[2][4][4];
        memcpy(submitted, context->polyOpa.d, sizeof(submitted));
        for (int joint = 0; joint < 2; ++joint) {
            for (int row = 0; row < 4; ++row) {
                for (int column = 0; column < 4; ++column) {
                    assert(fabsf(submitted[joint][row][column] - expected[joint][row][column]) < 1e-5f);
                }
            }
        }
    }
    assert(sArchiveOpens == opens);
    rootX[3] = 0;
    pelvisZ[3] = 0;
}

static void CheckHeldCap(PlayState *play, GraphicsContext empty, const Vec3f *origin, const char *poc1,
                         const char *poc2) {
    GraphicsContext *context = play->state.gfxCtx;
    const struct SM64MarioState state = {.action = 0x0C400201, .animID = 0x36, .animFrame = 18};
    const MarioSkinAppearance regular = {.capOnHead = true};
    const MarioSkinAppearance capless = {0};
    MarioSkinAppearance held = {.capInHand = true};

    ResetCache(poc1);
    *context = empty;
    assert(!MarioSkin_TryDraw(play, sRom, &state, origin, &held, NULL, NULL));
    assert(sArenaAllocations == 0 && context->polyOpa.p == empty.polyOpa.p && context->polyXlu.p == empty.polyXlu.p &&
           context->polyOpa.d == empty.polyOpa.d);
    // Putting the cap back on may finish in ACT_IDLE with the cap-on clip still active.
    assert(MarioSkin_TryDraw(play, sRom, &state, origin, &regular, NULL, NULL));
    CheckFrameCommands(empty.polyOpa.p, context->polyOpa.p, MARIO_SKIN_REGULAR, false);

    ResetCache(poc2);
    *context = empty;
    assert(MarioSkin_TryDraw(play, sRom, &state, origin, &capless, NULL, NULL));
    CheckFrameCommands(empty.polyOpa.p, context->polyOpa.p, MARIO_SKIN_CAPLESS, false);

    // The capless body is already cached. A missing held prop cannot leave a partial draw.
    const unsigned allocations = sArenaAllocations;
    *context = empty;
    sMarioSkinGeometry[MARIO_SKIN_LOOSE_CAP].checked = true;
    assert(!MarioSkin_TryDraw(play, sRom, &state, origin, &held, NULL, NULL));
    assert(sArenaAllocations == allocations && context->polyOpa.p == empty.polyOpa.p &&
           context->polyXlu.p == empty.polyXlu.p && context->polyOpa.d == empty.polyOpa.d);
    sMarioSkinGeometry[MARIO_SKIN_LOOSE_CAP].checked = false;

    // Draws for both the body and the prop must fit the same frame.
    const size_t bodySlots = MARIO_SKIN_DRAW_COMMANDS + (MARIO_SKIN_JOINT_COUNT * sizeof(Mtx) + 16) / sizeof(Gfx);
    Gfx *bodyOnlyTail = empty.polyOpa.p + bodySlots;
    context->polyOpa.d = bodyOnlyTail;
    assert(!MarioSkin_TryDraw(play, sRom, &state, origin, &held, NULL, NULL));
    assert(context->polyOpa.p == empty.polyOpa.p && context->polyXlu.p == empty.polyXlu.p &&
           context->polyOpa.d == bodyOnlyTail);

    const MarioSkinVariant variants[] = {MARIO_SKIN_CAPLESS, MARIO_SKIN_LOOSE_CAP};
    const size_t rightHand = 11;
    uint8_t *handZ = sRom + MARIO_SKIN_ANIMATION_BANK + FIXTURE_CLIP_OFFSET + MARIO_SKIN_CLIP_HEADER_SIZE +
                     (3 + 3 * rightHand + 2) * 4;
    float firstCap[4][4];
    const CrossoverMeshPose pose = { play, 10, 2, 3, { origin->x, origin->y, origin->z }, 0 };
    for (int pass = 0; pass < 2; ++pass) {
        held.vanish = pass != 0;
        handZ[3] = pass != 0 ? 2 : 0;
        *context = empty;
        assert(MarioSkin_TryDraw(play, sRom, &state, origin, &held, NULL, &pose));
        assert(sRecordedPose == &pose && sRecordedMatrices == (Mtx *)context->polyOpa.d);
        assert(sRecordedCap == MARIO_SKIN_LOOSE_CAP + 1);
        assert(held.vanish ? context->polyOpa.p == empty.polyOpa.p : context->polyXlu.p == empty.polyXlu.p);
        const Gfx *start = held.vanish ? empty.polyXlu.p : empty.polyOpa.p;
        const Gfx *end = held.vanish ? context->polyXlu.p : context->polyOpa.p;
        unsigned lists = 0;
        unsigned alpha = 255;
        const Mtx *matrices = NULL;
        float handOrigin[3];
        for (const Gfx *command = start; command < end; ++command) {
            if (command->words.w0 >> 24 == G_SETPRIMCOLOR) {
                alpha = command->words.w1 & 255;
            }
            if (command->words.w0 >> 24 == G_MOVEWORD &&
                (command->words.w0 & 0xFFFFFF) == (G_MW_SEGMENT << 16 | MARIO_SKIN_MATRIX_SEGMENT * 4)) {
                matrices = (const Mtx *)command->words.w1;
            }
            if (command->words.w0 >> 24 == G_DL) {
                assert(lists < sizeof(variants) / sizeof(variants[0]));
                assert(command->words.w1 == (uintptr_t)sMarioSkinGeometry[variants[lists]].displayList);
                assert(alpha == (held.vanish ? 100u : 255u));
                assert(matrices != NULL);
                if (lists == 0) {
                    float hand[4][4];
                    memcpy(hand, matrices + rightHand, sizeof(hand));
                    memcpy(handOrigin, hand[3], sizeof(handOrigin));
                } else if (pass == 0) {
                    memcpy(firstCap, matrices, sizeof(firstCap));
                } else {
                    float cap[4][4];
                    memcpy(cap, matrices, sizeof(cap));
                    // The cap turns 90 degrees around the animated hand, including its offset from the grip.
                    for (int row = 0; row < 3; ++row) {
                        assert(fabsf(cap[row][0] + firstCap[row][1]) < 1e-6f);
                        assert(fabsf(cap[row][1] - firstCap[row][0]) < 1e-6f);
                        assert(fabsf(cap[row][2] - firstCap[row][2]) < 1e-6f);
                    }
                    assert(fabsf(cap[3][0] - (handOrigin[0] - (firstCap[3][1] - handOrigin[1]))) < 1e-4f);
                    assert(fabsf(cap[3][1] - (handOrigin[1] + (firstCap[3][0] - handOrigin[0]))) < 1e-4f);
                    assert(fabsf(cap[3][2] - firstCap[3][2]) < 1e-4f);
                }
                ++lists;
            }
        }
        assert(lists == sizeof(variants) / sizeof(variants[0]) && alpha == 255);
    }
    handZ[3] = 0;
}

int main(int argc, char *argv[]) {
    const bool synthetic = argc == 4 && strcmp(argv[3], "--synthetic") == 0;
    assert(argc == 3 || synthetic);
    _Alignas(16) Gfx opa[512];
    _Alignas(16) Gfx xlu[64];
    Gfx *tail = opa + 512;
    const GraphicsContext empty = {{opa, tail}, {xlu, xlu + 64}};
    GraphicsContext context = empty;
    PlayState play = {{&context}};
    Vec3f origin = {10.f, 20.f, 30.f};
    struct SM64MarioState state = {0};
    const MarioSkinAppearance regular = {.capOnHead = true};
    const MarioSkinAppearance vanish = {.capOnHead = true, .vanish = true};
    const MarioSkinAppearance wing = {.capOnHead = true, .wing = true};
    const MarioSkinAppearance metal = {.capOnHead = true, .metal = true};
    BuildSyntheticAnimation();

    // Ineligible poses and full arenas leave the optional archive untouched.
    ResetCache(argv[2]);
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, NULL));
    state.action = 0x0C400201;
    context.polyOpa.d = opa + 1;
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, NULL));
    context = empty;
    context.polyXlu.d = xlu + 1;
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &vanish, NULL, NULL));
    assert(!MarioSkin_TryDrawLooseCap(&play, &origin, 0.f, &vanish));
    context = empty;
    state.animID = -1;
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, NULL));
    state.animID = 0xFF;
    state.action = 0x0400044A;
    state.animFrame = -2;
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, NULL));
    state = (struct SM64MarioState){.action = 0x03000894}; // Wing takeoff has a specific clip.
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &wing, NULL, NULL));
    state = (struct SM64MarioState){.action = 0x000042F6, .animID = 0xFF}; // The clip is outside the bank.
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &metal, NULL, NULL));
    state = (struct SM64MarioState){.action = 0x000044F2, .animID = 0x48}; // Underwater walk requires Metal.
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, NULL));
    state = (struct SM64MarioState){.action = 0x0C400201};
    assert(sArchiveLookups == 0 && sArenaAllocations == 0 && context.polyOpa.p == opa && context.polyXlu.p == xlu);

    ResetCache(NULL);
    for (int i = 0; i < 50; ++i) {
        assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, NULL));
        assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &metal, NULL, NULL));
    }
    assert(sArchiveLookups == 1 && sArchiveOpens == 0 && sArenaAllocations == 0);

    ResetCache("corrupt fixture");
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, NULL));
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, NULL));
    assert(sArchiveLookups == 1 && sArchiveOpens == 1 && sArenaAllocations == 0);

    // A first-release pack still draws the normal body. A missing mesh slot
    // falls back once without poisoning other slots or allocating matrices.
    ResetCache(argv[1]);
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &wing, NULL, NULL));
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &wing, NULL, NULL));
    assert(!MarioSkin_TryDrawLooseCap(&play, &origin, 0.f, &regular));
    assert(sArchiveOpens == 2 && sArenaAllocations == 0);
    assert(MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, NULL));
    assert(sArchiveOpens == 3 && sArenaAllocations == 1);
    CheckDisplayList(MARIO_SKIN_REGULAR, synthetic ? 1 : 19307, MARIO_SKIN_JOINT_COUNT);
    float root[4][4];
    memcpy(root, context.polyOpa.d, sizeof(root));
    assert(root[3][0] == 10.f && root[3][1] == 20.f && root[3][2] == 30.f);
    assert(root[0][0] == 1.f / 256.f && root[1][1] == 1.f / 256.f && root[2][2] == 1.f / 256.f);
    origin.x = 40000.f;
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, NULL));
    assert(sArenaAllocations == 1);
    origin.x = 10.f;
    CheckYawOnlyPoses(&play, empty, &origin);

    // The live draw publishes the matrices addressed by the graphics arena, with the actual graphics heading.
    const CrossoverMeshPose pose = { &play, 10, 2, 3, { origin.x, origin.y, origin.z }, 0 };
    state.action = MARIO_SKIN_ACT_FINISH_TURNING_AROUND;
    state.animID = MARIO_SKIN_ANIM_TURNING_PART2;
    context = empty;
    assert(MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular, NULL, &pose));
    assert(sRecordedPose == &pose && sRecordedMatrices == (Mtx *)context.polyOpa.d && sRecordedCap == 0);
    assert(sRecordedHeadingX == 0.f && sRecordedHeadingZ == -1.f / 8.f);
    state = (struct SM64MarioState){.action = MARIO_SKIN_ACT_IDLE};

    const struct {
        MarioSkinAppearance appearance;
        uint32_t triangles;
    } body[] = {
        [MARIO_SKIN_REGULAR] = {regular, 19307},
        [MARIO_SKIN_CAPLESS] = {{0}, 17411},
        [MARIO_SKIN_METAL] = {metal, 19307},
        [MARIO_SKIN_METAL_CAPLESS] = {{.metal = true}, 17411},
        [MARIO_SKIN_WING] = {wing, 22563},
        [MARIO_SKIN_METAL_WING] = {{.capOnHead = true, .metal = true, .wing = true}, 22563},
        [MARIO_SKIN_FIRE] = {{.capOnHead = true, .fire = true}, 19307},
        [MARIO_SKIN_FIRE_CAPLESS] = {{.fire = true}, 17411},
    };
    ResetCache(argv[2]);
    for (int i = 0; i < MARIO_SKIN_LOOSE_CAP; ++i) {
        context = empty;
        assert(MarioSkin_TryDraw(&play, sRom, &state, &origin, &body[i].appearance, NULL, NULL));
        assert(sArchiveOpens == (unsigned)i + 1);
        assert(context.polyXlu.p == xlu);
        CheckFrameCommands(opa, context.polyOpa.p, i, false);
        uint32_t fixtureTriangles = i == MARIO_SKIN_REGULAR ? 100 : (uint32_t)i + 2;
        CheckDisplayList(i, synthetic ? fixtureTriangles : body[i].triangles, MARIO_SKIN_JOINT_COUNT);
        assert(MarioSkin_TryDraw(&play, sRom, &state, &origin, &body[i].appearance, NULL, NULL));
        assert(sArchiveOpens == (unsigned)i + 1);
    }
    context = empty;
    assert(MarioSkin_TryDraw(&play, sRom, &state, &origin, &vanish, NULL, NULL));
    assert(sArchiveOpens == MARIO_SKIN_LOOSE_CAP && context.polyOpa.p == opa);
    assert(tail - context.polyOpa.d == MARIO_SKIN_JOINT_COUNT * sizeof(Mtx) / sizeof(Gfx));
    CheckFrameCommands(xlu, context.polyXlu.p, MARIO_SKIN_REGULAR, true);

    const struct {
        MarioSkinAppearance appearance;
        unsigned triangles;
    } loose[] = {
        {regular, 694},
        {metal, 694},
        {wing, 5632},
        {{.metal = true, .wing = true}, 5632},
        {{.fire = true}, 694},
    };
    for (int i = MARIO_SKIN_LOOSE_CAP; i < MARIO_SKIN_VARIANT_COUNT; ++i) {
        context = empty;
        const int index = i - MARIO_SKIN_LOOSE_CAP;
        assert(MarioSkin_TryDrawLooseCap(&play, &origin, 0.5f, &loose[index].appearance));
        assert(sArchiveOpens == (unsigned)i + 1);
        assert(tail - context.polyOpa.d == sizeof(Mtx) / sizeof(Gfx));
        CheckFrameCommands(opa, context.polyOpa.p, i, false);
        CheckDisplayList(i, synthetic ? (uint32_t)i + 2 : loose[index].triangles, 1);
    }
    context = empty;
    assert(MarioSkin_TryDrawLooseCap(&play, &origin, 0.5f, &vanish));
    assert(sArchiveLookups == MARIO_SKIN_VARIANT_COUNT && sArchiveOpens == MARIO_SKIN_VARIANT_COUNT);
    assert(context.polyOpa.p == opa);
    CheckFrameCommands(xlu, context.polyXlu.p, MARIO_SKIN_LOOSE_CAP, true);
    assert(!synthetic || sMarioSkinGeometry[MARIO_SKIN_REGULAR].usesEyeFrames);
    if (sMarioSkinEyes.frameSize) {
        assert(sMarioSkinGeometry[MARIO_SKIN_REGULAR].usesEyeFrames);
        assert(!sMarioSkinGeometry[MARIO_SKIN_METAL].usesEyeFrames);
        assert(!sMarioSkinGeometry[MARIO_SKIN_LOOSE_CAP].usesEyeFrames);
        CheckBlink(&play, empty, &origin);
    }
    CheckCapAndWaterPoses(&play, empty, &origin);
    CheckStockRootPoses(&play, empty, &origin);
    CheckHeldCap(&play, empty, &origin, argv[1], argv[2]);
    ResetCache(NULL);
    puts("PASS: triangle stream, compact batches, action poses, native angles, held caps, alpha, lazy reads and fallback");
    return 0;
}
