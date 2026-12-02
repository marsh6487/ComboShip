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

static uint8_t sRom[MARIO_SKIN_ROM_SIZE];

static void StoreU32(uint8_t *destination, uint32_t value) {
    destination[0] = value >> 24;
    destination[1] = value >> 16;
    destination[2] = value >> 8;
    destination[3] = value;
}

static void BuildSyntheticAnimation(void) {
    enum {
        CLIP_OFFSET = MARIO_SKIN_BANK_HEADER_SIZE + MARIO_SKIN_BANK_ENTRY_SIZE,
        VALUES_OFFSET = MARIO_SKIN_CLIP_HEADER_SIZE + MARIO_SKIN_CHANNEL_COUNT * 4,
        CLIP_LENGTH = VALUES_OFFSET + 2,
    };
    uint8_t *bank = sRom + MARIO_SKIN_ANIMATION_BANK;
    StoreU32(bank, 1);
    StoreU32(bank + MARIO_SKIN_BANK_HEADER_SIZE, CLIP_OFFSET);
    StoreU32(bank + MARIO_SKIN_BANK_HEADER_SIZE + 4, CLIP_LENGTH);
    uint8_t *clip = bank + CLIP_OFFSET;
    StoreU32(clip + 12, VALUES_OFFSET);
    StoreU32(clip + 16, MARIO_SKIN_CLIP_HEADER_SIZE);
    StoreU32(clip + 20, CLIP_LENGTH);
    for (int i = 0; i < MARIO_SKIN_CHANNEL_COUNT; ++i) {
        clip[MARIO_SKIN_CLIP_HEADER_SIZE + 4 * i + 1] = 1;
    }
}

static void CheckDisplayList(MarioSkinVariant variant, uint32_t expectedTriangles, uint32_t jointCount) {
    uint32_t triangles = 0;
    uint32_t matrixLoads = 0;
    uint32_t textures = 0;
    size_t count = 0;
    const Gfx *list = sMarioSkinGeometry[variant].displayList;
    assert(list != NULL);
    for (const Gfx *command = list; command->words.w0 >> 24 != G_ENDDL; ++command) {
        assert(++count < 20000);
        switch (command->words.w0 >> 24) {
        case G_MTX:
            assert(command->words.w1 >> 24 == MARIO_SKIN_MATRIX_SEGMENT);
            assert((command->words.w1 & 0x00FFFFFEu) % sizeof(Mtx) == 0);
            assert((command->words.w1 & 0x00FFFFFEu) / sizeof(Mtx) < jointCount);
            assert(command->words.w1 & 1);
            ++matrixLoads;
            break;
        case G_SETTIMG:
            assert((command->words.w1 & 7) == 0);
            ++textures;
            break;
        case G_TRI1:
            ++triangles;
            break;
        case G_TRI2:
            triangles += 2;
            break;
        }
    }
    assert(triangles == expectedTriangles && textures != 0 && matrixLoads != 0);
    printf("%s: %u triangles, %u textures, %u joint matrix loads\n", sMarioSkinEntries[variant], triangles, textures,
           matrixLoads);
}

static void ResetCache(const char *archive) {
    for (size_t i = 0; i < MARIO_SKIN_VARIANT_COUNT; ++i) {
        free(sMarioSkinGeometry[i].displayList);
        free(sMarioSkinGeometry[i].vertices);
        free(sMarioSkinGeometry[i].pixels);
    }
    memset(sMarioSkinGeometry, 0, sizeof(sMarioSkinGeometry));
    sMarioSkinArchiveMissing = false;
    sArchivePath = archive;
    sArchiveLookups = 0;
    sArchiveOpens = 0;
    sArenaAllocations = 0;
}

static void CheckFrameCommands(const Gfx *start, const Gfx *end, MarioSkinVariant variant, bool vanish) {
    assert(end > start && end - start <= MARIO_SKIN_DRAW_COMMANDS);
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

int main(int argc, char *argv[]) {
    // The CI archives use one triangle for POC1 and variant + 2 for POC2.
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
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular));
    state.action = 0x0C400201;
    context.polyOpa.d = opa + 1;
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular));
    context = empty;
    context.polyXlu.d = xlu + 1;
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &vanish));
    assert(!MarioSkin_TryDrawLooseCap(&play, &origin, 0.f, &vanish));
    context = empty;
    state.animID = -1;
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular));
    state.animID = 0;
    assert(sArchiveLookups == 0 && sArenaAllocations == 0 && context.polyOpa.p == opa && context.polyXlu.p == xlu);

    assert(MarioSkin_SupportsAction(0x03000894, 0xD0, &wing));
    assert(!MarioSkin_SupportsAction(0x03000894, 0, &wing));
    assert(!MarioSkin_SupportsAction(0x10880899, 0x2A, &wing));
    assert(!MarioSkin_SupportsAction(0x0C400201, 0x36, &regular));
    assert(MarioSkin_SupportsAction(0x080042F0, 0xC4, &metal));
    assert(MarioSkin_SupportsAction(0x000044F2, 0x48, &metal));
    assert(MarioSkin_SupportsAction(0x000044F8, 0x4D, &metal));
    assert(MarioSkin_SupportsAction(0x000044FA, 0x4E, &metal));
    assert(MarioSkin_SupportsAction(0x000042F6, 0x57, &metal));
    assert(!MarioSkin_SupportsAction(0x000042F6, 0x56, &metal));
    assert(!MarioSkin_SupportsAction(0x000044F2, 0x48, &regular));

    ResetCache(NULL);
    for (int i = 0; i < 50; ++i) {
        assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular));
        assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &metal));
    }
    assert(sArchiveLookups == 1 && sArchiveOpens == 0 && sArenaAllocations == 0);

    ResetCache("corrupt fixture");
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular));
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular));
    assert(sArchiveLookups == 1 && sArchiveOpens == 1 && sArenaAllocations == 0);

    // A first-release pack still draws the normal body. A missing mesh slot
    // falls back once without poisoning other slots or allocating matrices.
    ResetCache(argv[1]);
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &wing));
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &wing));
    assert(!MarioSkin_TryDrawLooseCap(&play, &origin, 0.f, &regular));
    assert(sArchiveOpens == 2 && sArenaAllocations == 0);
    assert(MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular));
    assert(sArchiveOpens == 3 && sArenaAllocations == 1);
    CheckDisplayList(MARIO_SKIN_REGULAR, synthetic ? 1 : 19307, MARIO_SKIN_JOINT_COUNT);
    float root[4][4];
    memcpy(root, context.polyOpa.d, sizeof(root));
    assert(root[3][0] == 10.f && root[3][1] == 20.f && root[3][2] == 30.f);
    assert(root[0][0] == 1.f / 256.f && root[1][1] == 1.f / 256.f && root[2][2] == 1.f / 256.f);
    origin.x = 40000.f;
    assert(!MarioSkin_TryDraw(&play, sRom, &state, &origin, &regular));
    assert(sArenaAllocations == 1);
    origin.x = 10.f;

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
        assert(MarioSkin_TryDraw(&play, sRom, &state, &origin, &body[i].appearance));
        assert(sArchiveOpens == (unsigned)i + 1);
        assert(context.polyXlu.p == xlu);
        CheckFrameCommands(opa, context.polyOpa.p, i, false);
        CheckDisplayList(i, synthetic ? (uint32_t)i + 2 : body[i].triangles, MARIO_SKIN_JOINT_COUNT);
        assert(MarioSkin_TryDraw(&play, sRom, &state, &origin, &body[i].appearance));
        assert(sArchiveOpens == (unsigned)i + 1);
    }
    context = empty;
    assert(MarioSkin_TryDraw(&play, sRom, &state, &origin, &vanish));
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
    ResetCache(NULL);
    puts("PASS: cap meshes and alpha, lazy reads, fallback, and bounded draw arenas");
    return 0;
}
