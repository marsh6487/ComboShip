#ifndef COMBO_MARIO_SKIN_RENDERER_H
#define COMBO_MARIO_SKIN_RENDERER_H

// Included by the Mario draw code in each game. Keep the archive and GPU data
// out of startup, the player tick, and the stock libsm64 geometry buffers.
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <zip.h>

#include "CrossoverAssetPath.h"
#include "MarioSkinAnimation.h"
#include "MarioSkinPack.h"

#define MARIO_SKIN_ARCHIVE "mario-skins/Render96_Mario_Mode.o2r"
#define MARIO_SKIN_MATRIX_SEGMENT 0x0D
#define MARIO_SKIN_ROM_SIZE (8u * 1024u * 1024u)
#define MARIO_SKIN_DRAW_COMMANDS 20

typedef struct MarioSkinAppearance {
    bool capOnHead;
    bool metal;
    bool wing;
    bool fire;
    bool vanish;
} MarioSkinAppearance;

typedef enum MarioSkinVariant {
    MARIO_SKIN_REGULAR,
    MARIO_SKIN_CAPLESS,
    MARIO_SKIN_METAL,
    MARIO_SKIN_METAL_CAPLESS,
    MARIO_SKIN_WING,
    MARIO_SKIN_METAL_WING,
    MARIO_SKIN_FIRE,
    MARIO_SKIN_FIRE_CAPLESS,
    MARIO_SKIN_LOOSE_CAP,
    MARIO_SKIN_LOOSE_METAL,
    MARIO_SKIN_LOOSE_WING,
    MARIO_SKIN_LOOSE_METAL_WING,
    MARIO_SKIN_LOOSE_FIRE,
    MARIO_SKIN_VARIANT_COUNT,
} MarioSkinVariant;

static const char* const sMarioSkinEntries[MARIO_SKIN_VARIANT_COUNT] = {
    [MARIO_SKIN_REGULAR] = "mario_skin/mesh",
    [MARIO_SKIN_CAPLESS] = "mario_skin/capless",
    [MARIO_SKIN_METAL] = "mario_skin/metal",
    [MARIO_SKIN_METAL_CAPLESS] = "mario_skin/metal_capless",
    [MARIO_SKIN_WING] = "mario_skin/wing",
    [MARIO_SKIN_METAL_WING] = "mario_skin/metal_wing",
    [MARIO_SKIN_FIRE] = "mario_skin/fire",
    [MARIO_SKIN_FIRE_CAPLESS] = "mario_skin/fire_capless",
    [MARIO_SKIN_LOOSE_CAP] = "mario_skin/loose_cap",
    [MARIO_SKIN_LOOSE_METAL] = "mario_skin/loose_metal",
    [MARIO_SKIN_LOOSE_WING] = "mario_skin/loose_wing",
    [MARIO_SKIN_LOOSE_METAL_WING] = "mario_skin/loose_metal_wing",
    [MARIO_SKIN_LOOSE_FIRE] = "mario_skin/loose_fire",
};

typedef struct MarioSkinGeometry {
    Vtx* vertices;
    Gfx* displayList;
    uint8_t* pixels;
    bool checked;
} MarioSkinGeometry;

static MarioSkinGeometry sMarioSkinGeometry[MARIO_SKIN_VARIANT_COUNT];
static bool sMarioSkinArchiveMissing;

static MarioSkinVariant MarioSkin_SelectBody(const MarioSkinAppearance* appearance) {
    if (!appearance->capOnHead) {
        if (appearance->metal) {
            return MARIO_SKIN_METAL_CAPLESS;
        }
        return appearance->fire ? MARIO_SKIN_FIRE_CAPLESS : MARIO_SKIN_CAPLESS;
    }
    if (appearance->metal) {
        return appearance->wing ? MARIO_SKIN_METAL_WING : MARIO_SKIN_METAL;
    }
    if (appearance->wing) {
        return MARIO_SKIN_WING;
    }
    return appearance->fire ? MARIO_SKIN_FIRE : MARIO_SKIN_REGULAR;
}

static bool MarioSkin_SupportsAction(uint32_t action, int32_t animation, const MarioSkinAppearance* appearance) {
    // These poses use the animation bank with ordinary world translation and
    // yaw. Full flight, for example, also needs the DLL's graphics pitch and bank.
    if (animation == 0x36) { // MARIO_ANIM_PUT_CAP_ON can end in ACT_IDLE.
        return false;
    }
    switch (action) {
        case 0x0C400201: // ACT_IDLE
        case 0x04000440: // ACT_WALKING (including running)
        case 0x04000445: // ACT_BRAKING
        case 0x03000880: // ACT_JUMP
        case 0x03000881: // ACT_DOUBLE_JUMP
        case 0x01000882: // ACT_TRIPLE_JUMP
        case 0x0100088C: // ACT_FREEFALL
        case 0x04000470: // ACT_JUMP_LAND
        case 0x04000471: // ACT_FREEFALL_LAND
        case 0x04000472: // ACT_DOUBLE_JUMP_LAND
        case 0x04000478: // ACT_TRIPLE_JUMP_LAND
        case 0x0C000230: // ACT_JUMP_LAND_STOP
        case 0x0C000231: // ACT_DOUBLE_JUMP_LAND_STOP
        case 0x0C000232: // ACT_FREEFALL_LAND_STOP
        case 0x0800023A: // ACT_TRIPLE_JUMP_LAND_STOP
        case 0x00800380: // ACT_PUNCHING
        case 0x00800457: // ACT_MOVE_PUNCHING
            return true;
        case 0x03000894: // ACT_FLYING_TRIPLE_JUMP
            return animation == 0xD0 || animation == 0x6F;
    }
    if (!appearance->metal || !appearance->capOnHead) {
        return false;
    }
    // Metal can use regular poses on the floor underwater. Require the
    // matching clip to avoid the last swimming or sinking frame at transitions.
    switch (action) {
        case 0x080042F0: // ACT_METAL_WATER_STANDING
            return animation == 0xC3 || animation == 0xC4 || animation == 0xC5;
        case 0x000044F2: // ACT_METAL_WATER_WALKING
            return animation == 0x48;
        case 0x000044F8: // ACT_METAL_WATER_JUMP
            return animation == 0x4D;
        case 0x000044FA: // ACT_METAL_WATER_JUMP_LAND
            return animation == 0x4D || animation == 0x4E;
        case 0x000042F6: // ACT_METAL_WATER_FALL_LAND
            return animation == 0x57;
        default:
            return false;
    }
}

static uint8_t* MarioSkin_ReadArchive(const char* path, const char* name, size_t* size) {
    FILE* stream = Nei_OpenCrossoverFile(path);
    if (stream == NULL) {
        return NULL;
    }
    if (fseek(stream, 0, SEEK_END) != 0) {
        fclose(stream);
        return NULL;
    }
    long compressedSize = ftell(stream);
    if (compressedSize <= 0 || compressedSize > MARIO_SKIN_PACK_MAX_BYTES || fseek(stream, 0, SEEK_SET) != 0) {
        fclose(stream);
        return NULL;
    }

    // FILE-based libzip opening reuses the game's UTF-8 path handling.
    zip_source_t* source = zip_source_filep_create(stream, 0, -1, NULL);
    if (source == NULL) {
        fclose(stream);
        return NULL;
    }
    zip_t* archive = zip_open_from_source(source, ZIP_RDONLY | ZIP_CHECKCONS, NULL);
    if (archive == NULL) {
        zip_source_free(source);
        return NULL;
    }

    uint8_t* data = NULL;
    zip_stat_t entry;
    zip_stat_init(&entry);
    zip_int64_t entryCount = zip_get_num_entries(archive, 0);
    const zip_uint64_t entryFields = ZIP_STAT_SIZE | ZIP_STAT_INDEX;
    if (entryCount > 0 && entryCount <= MARIO_SKIN_VARIANT_COUNT && zip_stat(archive, name, 0, &entry) == 0 &&
        (entry.valid & entryFields) == entryFields && entry.size > 0 && entry.size <= MARIO_SKIN_PACK_MAX_BYTES) {
        zip_file_t* mesh = zip_fopen_index(archive, entry.index, 0);
        if (mesh != NULL) {
            size_t length = (size_t)entry.size;
            data = (uint8_t*)malloc(length);
            if (data != NULL) {
                size_t offset = 0;
                while (offset < length) {
                    zip_int64_t count = zip_fread(mesh, data + offset, length - offset);
                    if (count <= 0 || (zip_uint64_t)count > length - offset) {
                        break;
                    }
                    offset += (size_t)count;
                }
                uint8_t end;
                if (offset != length || zip_fread(mesh, &end, 1) != 0) {
                    free(data);
                    data = NULL;
                }
            }
            if (zip_fclose(mesh) != 0) {
                free(data);
                data = NULL;
            }
        }
    }
    if (zip_close(archive) != 0) {
        zip_discard(archive);
        free(data);
        return NULL;
    }
    if (data != NULL) {
        *size = (size_t)entry.size;
    }
    return data;
}

static uint32_t MarioSkin_TextureMask(uint32_t size) {
    uint32_t mask = 0;
    while (size > 1) {
        size >>= 1;
        ++mask;
    }
    return mask;
}

static Gfx* MarioSkin_EmitMaterial(Gfx* gfx, MarioSkinMaterial material, const uint8_t* pixels) {
    gDPPipeSync(gfx++);
    if (material.width == 0) {
        gSPTexture(gfx++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
        gDPSetCombineLERP(gfx++, 0, 0, 0, SHADE, 0, 0, 0, PRIMITIVE, 0, 0, 0, SHADE, 0, 0, 0, PRIMITIVE);
    } else {
        const uint32_t maskS = MarioSkin_TextureMask(material.width);
        const uint32_t maskT = MarioSkin_TextureMask(material.height);
        gSPTexture(gfx++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
        gDPSetTextureImage(gfx++, G_IM_FMT_RGBA, G_IM_SIZ_32b, material.width, pixels);
        gDPSetTileCustom(gfx++, G_IM_FMT_RGBA, G_IM_SIZ_32b, material.width, material.height, 0, G_TX_WRAP, G_TX_WRAP,
                         maskS, maskT, G_TX_NOLOD, G_TX_NOLOD);
        gDPLoadSync(gfx++);
        gDPLoadTile(gfx++, G_TX_LOADTILE, 0, 0, (material.width - 1) << 2, (material.height - 1) << 2);
        gDPSetCombineLERP(gfx++, TEXEL0, 0, SHADE, 0, 0, 0, 0, PRIMITIVE, TEXEL0, 0, SHADE, 0, 0, 0, 0, PRIMITIVE);
    }
    return gfx;
}

static void MarioSkin_CreateGeometry(const MarioSkinPack* pack, MarioSkinGeometry* geometry, uint32_t jointCount) {
    if (jointCount < MARIO_SKIN_JOINT_COUNT) {
        for (uint32_t i = 0; i < pack->vertexCount; ++i) {
            if (MarioSkin_GetVertex(pack, i).joint >= jointCount) {
                return;
            }
        }
    }
    size_t pixelSize = 0;
    // Leave a few readable padding bytes after the last texture. The fast3d
    // texture path checks for an OTR string prefix before interpreting raw pixels.
    for (uint32_t i = 0; i < pack->materialCount; ++i) {
        MarioSkinMaterial material = MarioSkin_GetMaterial(pack, i);
        size_t size = (size_t)material.width * material.height * 4;
        // RGBA32 tiles use eight-byte line units (four pixels per unit).
        if (size != 0 && (material.width < 4 || (size >= 7 && memcmp(material.pixels, "__OTR__", 7) == 0))) {
            return;
        }
        pixelSize += size + 8;
    }

    // A matrix + vertex command per run of joint-local vertices, up to one run
    // per vertex. Each batch rounds its pair-of-triangles commands up.
    size_t commandCapacity =
        2 * pack->vertexCount + (pack->triangleCount + pack->batchCount) / 2 + 12 * pack->materialCount + 1;
    Gfx* displayList = (Gfx*)malloc(commandCapacity * sizeof(Gfx));
    Vtx* vertices = (Vtx*)malloc(pack->vertexCount * sizeof(Vtx));
    uint8_t* pixels = (uint8_t*)calloc(pixelSize, 1);
    if (displayList == NULL || vertices == NULL || pixels == NULL) {
        free(displayList);
        free(vertices);
        free(pixels);
        return;
    }

    // The wire image section can start at an odd address. Aligned pixel pointers
    // are required because fast3d tags odd addresses as segmented.
    uint8_t* materialPixels[MARIO_SKIN_PACK_MAX_MATERIALS];
    size_t pixelOffset = 0;
    for (uint32_t i = 0; i < pack->materialCount; ++i) {
        MarioSkinMaterial material = MarioSkin_GetMaterial(pack, i);
        size_t size = (size_t)material.width * material.height * 4;
        materialPixels[i] = pixels + pixelOffset;
        if (size != 0) {
            memcpy(materialPixels[i], material.pixels, size);
        }
        pixelOffset += size + 8;
    }

    for (uint32_t i = 0; i < pack->vertexCount; ++i) {
        MarioSkinVertex source = MarioSkin_GetVertex(pack, i);
        Vtx* dest = &vertices[i];
        dest->v.ob[0] = source.x;
        dest->v.ob[1] = source.y;
        dest->v.ob[2] = source.z;
        dest->v.flag = 0;
        dest->v.tc[0] = source.s;
        dest->v.tc[1] = source.t;
        dest->v.cn[0] = source.red;
        dest->v.cn[1] = source.green;
        dest->v.cn[2] = source.blue;
        dest->v.cn[3] = 255;
    }

    Gfx* gfx = displayList;
    uint32_t materialIndex = UINT32_MAX;
    for (uint32_t batchIndex = 0; batchIndex < pack->batchCount; ++batchIndex) {
        MarioSkinBatch batch = MarioSkin_GetBatch(pack, batchIndex);
        if (batch.materialIndex != materialIndex) {
            materialIndex = batch.materialIndex;
            gfx =
                MarioSkin_EmitMaterial(gfx, MarioSkin_GetMaterial(pack, materialIndex), materialPixels[materialIndex]);
        }
        for (uint32_t first = 0; first < batch.vertexCount;) {
            uint32_t joint = MarioSkin_GetVertex(pack, batch.vertexOffset + first).joint;
            uint32_t end = first + 1;
            while (end < batch.vertexCount && MarioSkin_GetVertex(pack, batch.vertexOffset + end).joint == joint) {
                ++end;
            }
            uintptr_t matrix = ((uintptr_t)MARIO_SKIN_MATRIX_SEGMENT << 24) | (joint * sizeof(Mtx)) | 1;
            gSPMatrix(gfx++, (Mtx*)matrix, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
            __gSPVertex(gfx++, vertices + batch.vertexOffset + first, end - first, first);
            first = end;
        }
        uint32_t face = 0;
        for (; face + 1 < batch.triangleCount; face += 2) {
            MarioSkinTriangle a = MarioSkin_GetTriangle(pack, batch.triangleOffset + face);
            MarioSkinTriangle b = MarioSkin_GetTriangle(pack, batch.triangleOffset + face + 1);
            gSP2Triangles(gfx++, a.index[0], a.index[1], a.index[2], 0, b.index[0], b.index[1], b.index[2], 0);
        }
        if (face < batch.triangleCount) {
            MarioSkinTriangle a = MarioSkin_GetTriangle(pack, batch.triangleOffset + face);
            gSP1Triangle(gfx++, a.index[0], a.index[1], a.index[2], 0);
        }
    }
    gSPEndDisplayList(gfx++);
    geometry->vertices = vertices;
    geometry->displayList = displayList;
    geometry->pixels = pixels;
}

static const Gfx* MarioSkin_LoadOnce(MarioSkinVariant variant, uint32_t jointCount) {
    MarioSkinGeometry* geometry = &sMarioSkinGeometry[variant];
    if (sMarioSkinArchiveMissing || geometry->checked) {
        return geometry->displayList;
    }
    geometry->checked = true;
    const char* path = Nei_FindCrossoverAsset(MARIO_SKIN_ARCHIVE);
    if (path == NULL) {
        sMarioSkinArchiveMissing = true;
        return NULL;
    }
    size_t size = 0;
    uint8_t* data = MarioSkin_ReadArchive(path, sMarioSkinEntries[variant], &size);
    MarioSkinPack pack;
    if (data != NULL && MarioSkin_ParsePack(data, size, &pack)) {
        MarioSkin_CreateGeometry(&pack, geometry, jointCount);
    }
    free(data);
    return geometry->displayList;
}

static bool MarioSkin_IsAvailable(MarioSkinVariant variant) {
    const MarioSkinGeometry* geometry = &sMarioSkinGeometry[variant];
    return geometry->displayList != NULL || (!sMarioSkinArchiveMissing && !geometry->checked);
}

static bool MarioSkin_HasArenaSpace(const TwoHeadGfxArena* arena, size_t size) {
    const uintptr_t head = (uintptr_t)arena->p;
    const uintptr_t tail = (uintptr_t)arena->d;
    return head != 0 && tail > head && tail - head >= size;
}

static bool MarioSkin_CanSubmit(const GraphicsContext* context, uint32_t jointCount, bool vanish) {
    // Like ordinary flex skeletons, the reusable list needs one matrix per
    // joint. Matrices always come from the OPA tail, including for Vanish.
    const size_t matrixSpace = jointCount * sizeof(Mtx) + 16;
    const size_t commandSpace = MARIO_SKIN_DRAW_COMMANDS * sizeof(Gfx);
    return MarioSkin_HasArenaSpace(&context->polyOpa, matrixSpace + (vanish ? 0 : commandSpace)) &&
           (!vanish || MarioSkin_HasArenaSpace(&context->polyXlu, commandSpace));
}

static bool MarioSkin_CanUseTranslation(float value) {
    // Fixed-point Mtx conversion requires finite, signed 16.16 values.
    return isfinite(value) && value >= -32768.f && value < 32768.f;
}

static bool MarioSkin_Submit(GraphicsContext* context, const Gfx* displayList, float transforms[][4][4],
                             uint32_t jointCount, bool vanish) {
    const size_t matricesSize = jointCount * sizeof(Mtx);
    Gfx* tail = context->polyOpa.d;
#ifdef GRAPH_ALLOC
    Mtx* matrices = (Mtx*)GRAPH_ALLOC(context, matricesSize);
#else
    Mtx* matrices = (Mtx*)Graph_Alloc(context, matricesSize);
#endif
    if (matrices == NULL) {
        context->polyOpa.d = tail;
        return false;
    }
    for (uint32_t i = 0; i < jointCount; ++i) {
        guMtxF2L(transforms[i], &matrices[i]);
    }

    Gfx** head = vanish ? &context->polyXlu.p : &context->polyOpa.p;
    Gfx* gfx = *head;
    gDPPipeSync(gfx++);
    gDPSetCycleType(gfx++, G_CYC_1CYCLE);
    if (vanish) {
        gDPSetRenderMode(gfx++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
    } else {
        gDPSetRenderMode(gfx++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    }
    gDPSetPrimColor(gfx++, 0, 0, 255, 255, 255, vanish ? 100 : 255);
    gDPSetAlphaCompare(gfx++, G_AC_NONE);
    gDPSetTextureLUT(gfx++, G_TT_NONE);
    gDPSetTexturePersp(gfx++, G_TP_PERSP);
    gDPSetTextureFilter(gfx++, G_TF_BILERP);
    gSPClearGeometryMode(gfx++, G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_CULL_BOTH | G_FOG);
    gSPSetGeometryMode(gfx++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK);
    gSPMatrix(gfx++, matrices, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_PUSH);
    __gSPSegment(gfx++, MARIO_SKIN_MATRIX_SEGMENT, (uintptr_t)matrices);
    __gSPDisplayList(gfx++, displayList);
    __gSPSegment(gfx++, MARIO_SKIN_MATRIX_SEGMENT, gSegments[MARIO_SKIN_MATRIX_SEGMENT]);
    gSPPopMatrix(gfx++, G_MTX_MODELVIEW);
    gSPTexture(gfx++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gfx++, G_CULL_BACK);
    if (vanish) {
        gDPPipeSync(gfx++);
        gDPSetPrimColor(gfx++, 0, 0, 255, 255, 255, 255);
    }
    *head = gfx;
    return true;
}

static bool MarioSkin_TryDraw(PlayState* play, const uint8_t* rom, const struct SM64MarioState* state,
                              const Vec3f* origin, const MarioSkinAppearance* appearance) {
    if (rom == NULL || !MarioSkin_SupportsAction(state->action, state->animID, appearance) ||
        !isfinite(state->faceAngle)) {
        return false;
    }

    GraphicsContext* context = play->state.gfxCtx;
    const MarioSkinVariant variant = MarioSkin_SelectBody(appearance);
    if (!MarioSkin_IsAvailable(variant) || !MarioSkin_CanSubmit(context, MARIO_SKIN_JOINT_COUNT, appearance->vanish)) {
        return false;
    }

    // Both hosts already validate and retain the 8 MiB US ROM before Mario is drawn.
    MarioSkinTransform pose[MARIO_SKIN_JOINT_COUNT];
    if (!MarioSkin_BuildPose(rom, MARIO_SKIN_ROM_SIZE, state->animID, state->animFrame, pose)) {
        return false;
    }
    const float s = sinf(state->faceAngle);
    const float c = cosf(state->faceAngle);
    // SM64's GeoLayout scales the actor by 1/4. ComboShip's Mario world scale
    // contributes another 1/4. Packed local positions use 16 units per source unit.
    const float poseScale = 1.f / 16.f;
    const float vertexScale = poseScale / 16.f;
    float transforms[MARIO_SKIN_JOINT_COUNT][4][4];
    for (uint32_t i = 0; i < MARIO_SKIN_JOINT_COUNT; ++i) {
        for (int axis = 0; axis < 4; ++axis) {
            float x = pose[i].m[0][axis];
            float y = pose[i].m[1][axis];
            float z = pose[i].m[2][axis];
            float scale = axis == 3 ? poseScale : vertexScale;
            transforms[i][axis][0] = (c * x + s * z) * scale;
            transforms[i][axis][1] = y * scale;
            transforms[i][axis][2] = (c * z - s * x) * scale;
            transforms[i][axis][3] = axis == 3 ? 1.f : 0.f;
        }
        transforms[i][3][0] += origin->x;
        transforms[i][3][1] += origin->y;
        transforms[i][3][2] += origin->z;
        for (int axis = 0; axis < 3; ++axis) {
            if (!MarioSkin_CanUseTranslation(transforms[i][3][axis])) {
                return false;
            }
        }
    }

    const Gfx* displayList = MarioSkin_LoadOnce(variant, MARIO_SKIN_JOINT_COUNT);
    return displayList != NULL &&
           MarioSkin_Submit(context, displayList, transforms, MARIO_SKIN_JOINT_COUNT, appearance->vanish);
}

static MarioSkinVariant MarioSkin_SelectLooseCap(const MarioSkinAppearance* appearance) {
    if (appearance->metal) {
        return appearance->wing ? MARIO_SKIN_LOOSE_METAL_WING : MARIO_SKIN_LOOSE_METAL;
    }
    if (appearance->wing) {
        return MARIO_SKIN_LOOSE_WING;
    }
    return appearance->fire ? MARIO_SKIN_LOOSE_FIRE : MARIO_SKIN_LOOSE_CAP;
}

static bool MarioSkin_TryDrawLooseCap(PlayState* play, const Vec3f* origin, float yaw,
                                      const MarioSkinAppearance* appearance) {
    if (!isfinite(yaw) || !MarioSkin_CanUseTranslation(origin->x) || !MarioSkin_CanUseTranslation(origin->y) ||
        !MarioSkin_CanUseTranslation(origin->z)) {
        return false;
    }
    GraphicsContext* context = play->state.gfxCtx;
    const MarioSkinVariant variant = MarioSkin_SelectLooseCap(appearance);
    if (!MarioSkin_IsAvailable(variant) || !MarioSkin_CanSubmit(context, 1, appearance->vanish)) {
        return false;
    }
    const Gfx* displayList = MarioSkin_LoadOnce(variant, 1);
    if (displayList == NULL) {
        return false;
    }

    // Match the classic projectile width of about 27 world units. The source
    // cap spans 248 units and the packed positions have 16 steps per unit.
    const float scale = 27.f / (248.f * 16.f);
    const float s = sinf(yaw) * scale;
    const float c = cosf(yaw) * scale;
    float transforms[1][4][4] = { {
        { c, 0.f, -s, 0.f },
        { 0.f, scale, 0.f, 0.f },
        { s, 0.f, c, 0.f },
        { origin->x, origin->y, origin->z, 1.f },
    } };
    return MarioSkin_Submit(context, displayList, transforms, 1, appearance->vanish);
}

#endif
