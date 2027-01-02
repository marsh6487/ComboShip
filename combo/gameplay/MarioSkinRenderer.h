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
#include "MarioSkinFrameInterpolation.h"
#include "MarioSkinPack.h"
#include "MarioSkinRoot.h"

#define MARIO_SKIN_ARCHIVE "mario-skins/Render96_Mario_Mode.o2r"
#define MARIO_SKIN_EYE_ENTRY "mario_skin/eyes"
#define MARIO_SKIN_EYE_SEGMENT 0x0C
#define MARIO_SKIN_MATRIX_SEGMENT 0x0D
#define MARIO_SKIN_ROM_SIZE (8u * 1024u * 1024u)
#define MARIO_SKIN_DRAW_COMMANDS 20

enum {
    // Fast3D's F3DEX2 interpreter exposes 64 loaded vertex slots.
    MARIO_SKIN_VERTEX_CACHE_SIZE = 64,
    MARIO_SKIN_PELVIS_JOINT = 1,
    MARIO_SKIN_RIGHT_HAND_JOINT = 11,
    MARIO_SKIN_ACT_IDLE = 0x0C400201,
    MARIO_SKIN_ACT_WALKING = 0x04000440,
    MARIO_SKIN_ACT_FINISH_TURNING_AROUND = 0x00000444,
    MARIO_SKIN_ACT_SIDE_FLIP = 0x01000887,
    MARIO_SKIN_ACT_SIDE_FLIP_LAND = 0x04000473,
    MARIO_SKIN_ACT_SIDE_FLIP_LAND_STOP = 0x0C000233,
    MARIO_SKIN_ANIM_PUT_CAP_ON = 0x36,
    MARIO_SKIN_ANIM_TURNING_PART2 = 0xBD,
    MARIO_SKIN_ANIM_SIDE_FLIP_LAND = 0xBE,
    MARIO_SKIN_ANIM_SIDE_FLIP = 0xBF,
};

typedef struct MarioSkinAppearance {
    bool capOnHead;
    bool capInHand;
    bool metal;
    bool wing;
    bool fire;
    bool vanish;
    MarioSkinEyeFrame eyes;
} MarioSkinAppearance;

typedef enum MarioSkinPoseMode {
    MARIO_SKIN_UNSUPPORTED,
    MARIO_SKIN_MOVEMENT_YAW,
    MARIO_SKIN_PREFER_GRAPHICS_ROOT,
    MARIO_SKIN_REQUIRE_GRAPHICS_ROOT,
} MarioSkinPoseMode;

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
    bool usesEyeFrames;
} MarioSkinGeometry;

typedef struct MarioSkinDrawBatch {
    uint32_t vertexCount;
    uint32_t triangleCount;
    uint32_t vertices[MARIO_SKIN_VERTEX_CACHE_SIZE];
    MarioSkinTriangle triangles[MARIO_SKIN_PACK_MAX_BATCH_TRIANGLES];
} MarioSkinDrawBatch;

static MarioSkinGeometry sMarioSkinGeometry[MARIO_SKIN_VARIANT_COUNT];
static bool sMarioSkinArchiveMissing;
static MarioSkinEyes sMarioSkinEyes;
static bool sMarioSkinEyesChecked;

static MarioSkinEyeFrame MarioSkin_BlinkFrame(uint32_t tick) {
    static const MarioSkinEyeFrame blink[] = {
        MARIO_SKIN_EYES_HALF_OPEN,
        MARIO_SKIN_EYES_CLOSED,
        MARIO_SKIN_EYES_CLOSED,
        MARIO_SKIN_EYES_HALF_OPEN,
    };
    const uint32_t phase = tick % 96;
    return phase < 92 ? MARIO_SKIN_EYES_OPEN : blink[phase - 92];
}

static MarioSkinVariant MarioSkin_SelectBody(const MarioSkinAppearance* appearance) {
    if (!appearance->capOnHead || appearance->capInHand) {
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

static MarioSkinPoseMode MarioSkin_GetPoseMode(uint32_t action, int32_t animation,
                                               const MarioSkinAppearance* appearance) {
    switch (action) {
        case MARIO_SKIN_ACT_IDLE:
            // A completed cap-on or side flip can report idle before its final pose is replaced.
            if (animation == MARIO_SKIN_ANIM_PUT_CAP_ON || animation == MARIO_SKIN_ANIM_SIDE_FLIP_LAND) {
                return MARIO_SKIN_PREFER_GRAPHICS_ROOT;
            }
            return MARIO_SKIN_MOVEMENT_YAW;
        case MARIO_SKIN_ACT_WALKING:
            return animation == MARIO_SKIN_ANIM_TURNING_PART2 ? MARIO_SKIN_PREFER_GRAPHICS_ROOT
                                                              : MARIO_SKIN_MOVEMENT_YAW;
        case 0x00000443: // ACT_TURNING_AROUND
        case MARIO_SKIN_ACT_FINISH_TURNING_AROUND:
            return MARIO_SKIN_PREFER_GRAPHICS_ROOT;
        case 0x04000445: // ACT_BRAKING
        case 0x0C00023D: // ACT_BRAKING_STOP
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
            return MARIO_SKIN_MOVEMENT_YAW;

        // Ground movement, braking out of specialty jumps, and climbing.
        case 0x0400044A: // ACT_DECELERATING
        case 0x01000883: // ACT_BACKFLIP
        case 0x0400047A: // ACT_BACKFLIP_LAND
        case 0x0800022F: // ACT_BACKFLIP_LAND_STOP
        case MARIO_SKIN_ACT_SIDE_FLIP:
        case MARIO_SKIN_ACT_SIDE_FLIP_LAND:
        case MARIO_SKIN_ACT_SIDE_FLIP_LAND_STOP:
        case 0x03000888: // ACT_LONG_JUMP
        case 0x00000479: // ACT_LONG_JUMP_LAND
        case 0x0800023B: // ACT_LONG_JUMP_LAND_STOP
        case 0x03000886: // ACT_WALL_KICK_AIR
        case 0x000008A7: // ACT_AIR_HIT_WALL
        case 0x0C400209: // ACT_STANDING_AGAINST_WALL
        case 0x0C008220: // ACT_CROUCHING
        case 0x0C008221: // ACT_START_CROUCHING
        case 0x0C008222: // ACT_STOP_CROUCHING
        case 0x0C008223: // ACT_START_CRAWLING
        case 0x0C008224: // ACT_STOP_CRAWLING
        case 0x04008448: // ACT_CRAWLING
        case 0x08100340: // ACT_HOLDING_POLE
        case 0x00100341: // ACT_GRAB_POLE_SLOW
        case 0x00100342: // ACT_GRAB_POLE_FAST
        case 0x00100343: // ACT_CLIMBING_POLE
        case 0x00100344: // ACT_TOP_OF_POLE_TRANSITION
        case 0x00100345: // ACT_TOP_OF_POLE
        case 0x0300088D: // ACT_TOP_OF_POLE_JUMP
        case 0x0800034B: // ACT_LEDGE_GRAB
        case 0x0000054C: // ACT_LEDGE_CLIMB_SLOW_1
        case 0x0000054D: // ACT_LEDGE_CLIMB_SLOW_2
        case 0x0000054E: // ACT_LEDGE_CLIMB_DOWN
        case 0x0000054F: // ACT_LEDGE_CLIMB_FAST
        // Slides, attacks and their recovery poses.
        case 0x04808459: // ACT_CROUCH_SLIDE
        case 0x0188088A: // ACT_DIVE
        case 0x00880456: // ACT_DIVE_SLIDE
        case 0x00000386: // ACT_STOMACH_SLIDE_STOP
        case 0x00840452: // ACT_BUTT_SLIDE
        case 0x008C0453: // ACT_STOMACH_SLIDE
        case 0x0300088E: // ACT_BUTT_SLIDE_AIR
        case 0x0C00023E: // ACT_BUTT_SLIDE_STOP
        case 0x010008A6: // ACT_FORWARD_ROLLOUT
        case 0x010008AD: // ACT_BACKWARD_ROLLOUT
        case 0x008008A9: // ACT_GROUND_POUND
        case 0x0080023C: // ACT_GROUND_POUND_LAND
        case 0x018008AA: // ACT_SLIDE_KICK
        case 0x018008AC: // ACT_JUMP_KICK
        case 0x0080045A: // ACT_SLIDE_KICK_SLIDE
        case 0x08000225: // ACT_SLIDE_KICK_SLIDE_STOP
        case 0x00020449: // ACT_BURNING_GROUND (environmental lava)
        case 0x010208B4: // ACT_BURNING_JUMP
        case 0x010208B5: // ACT_BURNING_FALL
        case 0x00020460: // ACT_HARD_BACKWARD_GROUND_KB
        case 0x00020461: // ACT_HARD_FORWARD_GROUND_KB
        case 0x00020464: // ACT_SOFT_BACKWARD_GROUND_KB
        case 0x00020465: // ACT_SOFT_FORWARD_GROUND_KB
        case 0x010208B2: // ACT_HARD_BACKWARD_AIR_KB
        case 0x010208B3: // ACT_HARD_FORWARD_AIR_KB
        case 0x010208B0: // ACT_BACKWARD_AIR_KB
        case 0x010208B1: // ACT_FORWARD_AIR_KB
        case 0x00020462: // ACT_BACKWARD_GROUND_KB
        case 0x00020463: // ACT_FORWARD_GROUND_KB
        case 0x010208B6: // ACT_SOFT_BONK
        // Sleep, interaction and the ComboShip additions to libsm64.
        case 0x0C400202: // ACT_START_SLEEPING
        case 0x0C000203: // ACT_SLEEPING
        case 0x0C000204: // ACT_WAKING_UP
        case 0x08000207: // ACT_HOLD_IDLE
        case 0x00000442: // ACT_HOLD_WALKING
        case 0x0000044B: // ACT_HOLD_DECELERATING
        case 0x00000383: // ACT_PICKING_UP
        case 0x00000385: // ACT_DIVE_PICKING_UP
        case 0x00000387: // ACT_PLACING_DOWN
        case 0x80000588: // ACT_THROWING
        case 0x830008AB: // ACT_AIR_THROW
        case 0x030008A0: // ACT_HOLD_JUMP
        case 0x010008A1: // ACT_HOLD_FREEFALL
        case 0x00000474: // ACT_HOLD_JUMP_LAND
        case 0x00000475: // ACT_HOLD_FREEFALL_LAND
        case 0x08000234: // ACT_HOLD_JUMP_LAND_STOP
        case 0x08000235: // ACT_HOLD_FREEFALL_LAND_STOP
        case 0x0000133D: // ACT_PUTTING_ON_CAP
        case 0x8000058A: // SM64_ACT_CAP_THROW
        case 0x03000884: // SM64_ACT_CAP_BOUNCE
        case 0x00808441: // SM64_ACT_ROLL
        case 0x01000889: // ACT_WATER_JUMP
            return MARIO_SKIN_PREFER_GRAPHICS_ROOT;

        // These poses depend on procedural pitch, bank or spin in the graphics node.
        case 0x108008A4: // ACT_TWIRLING
        case 0x18800238: // ACT_TWIRL_LAND
        case 0x380022C0: // ACT_WATER_IDLE
        case 0x300022C2: // ACT_WATER_ACTION_END
        case 0x300024D0: // ACT_BREASTSTROKE
        case 0x300024D1: // ACT_SWIMMING_END
        case 0x300024D2: // ACT_FLUTTER_KICK
        case 0x300022E2: // ACT_WATER_PLUNGE
            return MARIO_SKIN_REQUIRE_GRAPHICS_ROOT;
        case 0x10880899: // ACT_FLYING
            return appearance->wing ? MARIO_SKIN_REQUIRE_GRAPHICS_ROOT : MARIO_SKIN_UNSUPPORTED;
        case 0x03000894: // ACT_FLYING_TRIPLE_JUMP
            return animation == 0xD0 || animation == 0x6F ? MARIO_SKIN_MOVEMENT_YAW : MARIO_SKIN_UNSUPPORTED;
    }
    if (!appearance->metal) {
        return MARIO_SKIN_UNSUPPORTED;
    }

    // Metal's underwater actions can retain the previous clip for a frame at each landing.
    switch (action) {
        case 0x080042F0: // ACT_METAL_WATER_STANDING
        case 0x000044F2: // ACT_METAL_WATER_WALKING
        case 0x000042F4: // ACT_METAL_WATER_FALLING
        case 0x000044F8: // ACT_METAL_WATER_JUMP
        case 0x000044FA: // ACT_METAL_WATER_JUMP_LAND
        case 0x000042F6: // ACT_METAL_WATER_FALL_LAND
            return MARIO_SKIN_PREFER_GRAPHICS_ROOT;
        default:
            return MARIO_SKIN_UNSUPPORTED;
    }
}

static uint8_t* MarioSkin_ReadEntry(zip_t* archive, const char* name, size_t* size) {
    uint8_t* data = NULL;
    zip_stat_t entry;
    zip_stat_init(&entry);
    const zip_uint64_t entryFields = ZIP_STAT_SIZE | ZIP_STAT_INDEX;
    if (zip_stat(archive, name, 0, &entry) == 0 && (entry.valid & entryFields) == entryFields && entry.size > 0 &&
        entry.size <= MARIO_SKIN_PACK_MAX_BYTES) {
        zip_file_t* mesh = zip_fopen_index(archive, entry.index, 0);
        if (mesh != NULL) {
            size_t length = (size_t)entry.size;
            // Raw texture resources can be probed for an OTR signature in Fast3D.
            data = (uint8_t*)malloc(length + 8);
            if (data != NULL) {
                memset(data + length, 0, 8);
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
    if (data != NULL) {
        *size = (size_t)entry.size;
    }
    return data;
}

static uint8_t* MarioSkin_ReadArchive(const char* path, const char* name, size_t* size, bool loadEyes) {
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

    const zip_int64_t entryCount = zip_get_num_entries(archive, 0);
    uint8_t* data = NULL;
    uint8_t* eyes = NULL;
    size_t eyeSize = 0;
    if (entryCount > 0 && entryCount <= MARIO_SKIN_VARIANT_COUNT + 1) {
        data = MarioSkin_ReadEntry(archive, name, size);
        if (data != NULL && loadEyes && !sMarioSkinEyesChecked) {
            sMarioSkinEyesChecked = true;
            eyes = MarioSkin_ReadEntry(archive, MARIO_SKIN_EYE_ENTRY, &eyeSize);
        }
    }
    if (zip_close(archive) != 0) {
        zip_discard(archive);
        free(data);
        free(eyes);
        return NULL;
    }
    // Accepted frames back all of the cached body variants for the session.
    if (eyes != NULL && !MarioSkin_ParseEyes(eyes, eyeSize, &sMarioSkinEyes)) {
        free(eyes);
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

static bool MarioSkin_AppendBatch(const MarioSkinPack* pack, const MarioSkinBatch* source, MarioSkinDrawBatch* batch) {
    if (batch->triangleCount + source->triangleCount > MARIO_SKIN_PACK_MAX_BATCH_TRIANGLES) {
        return false;
    }

    // Keep vertex identities exact, including the joint, UVs and baked color.
    // Commit the counts only once the complete source batch fits.
    uint8_t slots[MARIO_SKIN_PACK_MAX_BATCH_VERTICES];
    uint32_t vertexCount = batch->vertexCount;
    for (uint32_t i = 0; i < source->vertexCount; ++i) {
        const uint32_t vertex = source->vertexOffset + i;
        const uint8_t* bytes = pack->vertices + vertex * MARIO_SKIN_PACK_VERTEX_SIZE;
        uint32_t slot = 0;
        while (slot < vertexCount) {
            const uint8_t* candidate = pack->vertices + batch->vertices[slot] * MARIO_SKIN_PACK_VERTEX_SIZE;
            if (memcmp(bytes, candidate, MARIO_SKIN_PACK_VERTEX_SIZE) == 0) {
                break;
            }
            ++slot;
        }
        if (slot == vertexCount) {
            if (vertexCount == MARIO_SKIN_VERTEX_CACHE_SIZE) {
                return false;
            }
            batch->vertices[vertexCount++] = vertex;
        }
        slots[i] = slot;
    }

    batch->vertexCount = vertexCount;
    for (uint32_t i = 0; i < source->triangleCount; ++i) {
        const MarioSkinTriangle face = MarioSkin_GetTriangle(pack, source->triangleOffset + i);
        batch->triangles[batch->triangleCount++] =
            (MarioSkinTriangle){ { slots[face.index[0]], slots[face.index[1]], slots[face.index[2]] } };
    }
    return true;
}

static Gfx* MarioSkin_EmitBatch(Gfx* gfx, const MarioSkinPack* pack, const MarioSkinDrawBatch* batch, Vtx* vertices,
                                uint32_t* activeJoint) {
    // Lay out each joint's vertices contiguously while retaining the face order.
    MarioSkinVertex source[MARIO_SKIN_VERTEX_CACHE_SIZE];
    uint32_t jointEnds[MARIO_SKIN_JOINT_COUNT] = { 0 };
    for (uint32_t i = 0; i < batch->vertexCount; ++i) {
        source[i] = MarioSkin_GetVertex(pack, batch->vertices[i]);
        ++jointEnds[source[i].joint];
    }
    for (uint32_t joint = 0, offset = 0; joint < MARIO_SKIN_JOINT_COUNT; ++joint) {
        const uint32_t count = jointEnds[joint];
        jointEnds[joint] = offset;
        offset += count;
    }

    uint8_t slots[MARIO_SKIN_VERTEX_CACHE_SIZE];
    for (uint32_t i = 0; i < batch->vertexCount; ++i) {
        const MarioSkinVertex vertex = source[i];
        const uint32_t slot = jointEnds[vertex.joint]++;
        slots[i] = slot;
        vertices[slot].v = (Vtx_t){
            { vertex.x, vertex.y, vertex.z }, 0, { vertex.s, vertex.t }, { vertex.red, vertex.green, vertex.blue, 255 }
        };
    }
    for (uint32_t joint = 0, first = 0; joint < MARIO_SKIN_JOINT_COUNT; ++joint) {
        const uint32_t end = jointEnds[joint];
        if (end == first) {
            continue;
        }
        if (joint != *activeJoint) {
            const uintptr_t matrix = ((uintptr_t)MARIO_SKIN_MATRIX_SEGMENT << 24) | (joint * sizeof(Mtx)) | 1;
            gSPMatrix(gfx++, (Mtx*)matrix, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
            *activeJoint = joint;
        }
        __gSPVertex(gfx++, vertices + first, end - first, first);
        first = end;
    }

    uint32_t i = 0;
    for (; i + 1 < batch->triangleCount; i += 2) {
        const MarioSkinTriangle a = batch->triangles[i];
        const MarioSkinTriangle b = batch->triangles[i + 1];
        gSP2Triangles(gfx++, slots[a.index[0]], slots[a.index[1]], slots[a.index[2]], 0, slots[b.index[0]],
                      slots[b.index[1]], slots[b.index[2]], 0);
    }
    if (i < batch->triangleCount) {
        const MarioSkinTriangle face = batch->triangles[i];
        gSP1Triangle(gfx++, slots[face.index[0]], slots[face.index[1]], slots[face.index[2]], 0);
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
    bool usesEyeFrames = false;
    bool eyeMaterials[MARIO_SKIN_PACK_MAX_MATERIALS] = { false };
    // Leave a few readable padding bytes after the last texture. The fast3d
    // texture path checks for an OTR string prefix before interpreting raw pixels.
    for (uint32_t i = 0; i < pack->materialCount; ++i) {
        MarioSkinMaterial material = MarioSkin_GetMaterial(pack, i);
        size_t size = (size_t)material.width * material.height * 4;
        // RGBA32 tiles use eight-byte line units (four pixels per unit).
        if (size != 0 && (material.width < 4 || (size >= 7 && memcmp(material.pixels, "__OTR__", 7) == 0))) {
            return;
        }
        eyeMaterials[i] = jointCount == MARIO_SKIN_JOINT_COUNT && sMarioSkinEyes.frameSize != 0 &&
                          material.width == sMarioSkinEyes.width && material.height == sMarioSkinEyes.height &&
                          memcmp(material.pixels, sMarioSkinEyes.frames[MARIO_SKIN_EYES_OPEN], size) == 0;
        usesEyeFrames |= eyeMaterials[i];
        if (!eyeMaterials[i]) {
            pixelSize += size + 8;
        }
    }

    // A matrix + vertex command per run of joint-local vertices, up to one run
    // per vertex. Each batch rounds its pair-of-triangles commands up.
    size_t commandCapacity =
        2 * pack->vertexCount + (pack->triangleCount + pack->batchCount) / 2 + 12 * pack->materialCount + 1;
    Gfx* displayList = (Gfx*)malloc(commandCapacity * sizeof(Gfx));
    Vtx* vertices = (Vtx*)malloc(pack->vertexCount * sizeof(Vtx));
    uint8_t* pixels = (uint8_t*)calloc(pixelSize + 8, 1);
    if (displayList == NULL || vertices == NULL || pixels == NULL) {
        free(displayList);
        free(vertices);
        free(pixels);
        return;
    }

    // The wire image section can start at an odd address. Aligned pixel pointers
    // are required because fast3d tags odd addresses as segmented.
    const uint8_t* materialPixels[MARIO_SKIN_PACK_MAX_MATERIALS];
    size_t pixelOffset = 0;
    for (uint32_t i = 0; i < pack->materialCount; ++i) {
        MarioSkinMaterial material = MarioSkin_GetMaterial(pack, i);
        size_t size = (size_t)material.width * material.height * 4;
        if (eyeMaterials[i]) {
            // The odd bit tags a Fast3D segment address. Draws bind the frame to segment 0x0C.
            materialPixels[i] = (const uint8_t*)(uintptr_t)((MARIO_SKIN_EYE_SEGMENT << 24) | 1);
            continue;
        }
        materialPixels[i] = pixels + pixelOffset;
        if (size != 0) {
            memcpy(pixels + pixelOffset, material.pixels, size);
        }
        pixelOffset += size + 8;
    }

    Gfx* gfx = displayList;
    uint32_t materialIndex = UINT32_MAX;
    uint32_t activeJoint = UINT32_MAX;
    Vtx* dest = vertices;
    for (uint32_t i = 0; i < pack->batchCount;) {
        MarioSkinBatch next = MarioSkin_GetBatch(pack, i);
        if (next.materialIndex != materialIndex) {
            materialIndex = next.materialIndex;
            gfx =
                MarioSkin_EmitMaterial(gfx, MarioSkin_GetMaterial(pack, materialIndex), materialPixels[materialIndex]);
        }
        // Every validated archive batch fits an empty draw batch. Merge adjacent
        // batches for the same material into the larger Fast3D vertex cache.
        MarioSkinDrawBatch batch;
        batch.vertexCount = 0;
        batch.triangleCount = 0;
        do {
            if (!MarioSkin_AppendBatch(pack, &next, &batch)) {
                break;
            }
            ++i;
            if (i == pack->batchCount) {
                break;
            }
            next = MarioSkin_GetBatch(pack, i);
        } while (next.materialIndex == materialIndex);
        gfx = MarioSkin_EmitBatch(gfx, pack, &batch, dest, &activeJoint);
        dest += batch.vertexCount;
    }
    gSPEndDisplayList(gfx++);
    geometry->vertices = vertices;
    geometry->displayList = displayList;
    geometry->pixels = pixels;
    geometry->usesEyeFrames = usesEyeFrames;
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
    uint8_t* data =
        MarioSkin_ReadArchive(path, sMarioSkinEntries[variant], &size, jointCount == MARIO_SKIN_JOINT_COUNT);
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

static bool MarioSkin_CanSubmit(const GraphicsContext* context, uint32_t jointCount, bool vanish, bool heldCap,
                                bool eyes) {
    // Like ordinary flex skeletons, the reusable list needs one matrix per
    // joint. Matrices always come from the OPA tail, including for Vanish.
    const size_t matrixSpace = (jointCount + heldCap) * sizeof(Mtx) + 16;
    const size_t commandSpace = (MARIO_SKIN_DRAW_COMMANDS + 2 * (heldCap + eyes)) * sizeof(Gfx);
    return MarioSkin_HasArenaSpace(&context->polyOpa, matrixSpace + (vanish ? 0 : commandSpace)) &&
           (!vanish || MarioSkin_HasArenaSpace(&context->polyXlu, commandSpace));
}

static bool MarioSkin_CanUseTranslation(float value) {
    // Fixed-point Mtx conversion requires finite, signed 16.16 values.
    return isfinite(value) && value >= -32768.f && value < 32768.f;
}

static Mtx* MarioSkin_Submit(GraphicsContext* context, const Gfx* displayList, float transforms[][4][4],
                             uint32_t jointCount, bool vanish, const Gfx* heldCap, const uint8_t* eyes) {
    if (!MarioSkin_CanSubmit(context, jointCount, vanish, heldCap != NULL, eyes != NULL)) {
        return NULL;
    }
    const uint32_t matrixCount = jointCount + (heldCap != NULL);
    const size_t matricesSize = matrixCount * sizeof(Mtx);
    Gfx* tail = context->polyOpa.d;
#ifdef GRAPH_ALLOC
    Mtx* matrices = (Mtx*)GRAPH_ALLOC(context, matricesSize);
#else
    Mtx* matrices = (Mtx*)Graph_Alloc(context, matricesSize);
#endif
    if (matrices == NULL) {
        context->polyOpa.d = tail;
        return NULL;
    }
    for (uint32_t i = 0; i < matrixCount; ++i) {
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
    if (eyes != NULL) {
        __gSPSegment(gfx++, MARIO_SKIN_EYE_SEGMENT, (uintptr_t)eyes);
    }
    __gSPDisplayList(gfx++, displayList);
    if (eyes != NULL) {
        __gSPSegment(gfx++, MARIO_SKIN_EYE_SEGMENT, gSegments[MARIO_SKIN_EYE_SEGMENT]);
    }
    if (heldCap != NULL) {
        __gSPSegment(gfx++, MARIO_SKIN_MATRIX_SEGMENT, (uintptr_t)(matrices + jointCount));
        __gSPDisplayList(gfx++, heldCap);
    }
    __gSPSegment(gfx++, MARIO_SKIN_MATRIX_SEGMENT, gSegments[MARIO_SKIN_MATRIX_SEGMENT]);
    gSPPopMatrix(gfx++, G_MTX_MODELVIEW);
    gSPTexture(gfx++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gfx++, G_CULL_BACK);
    if (vanish) {
        gDPPipeSync(gfx++);
        gDPSetPrimColor(gfx++, 0, 0, 255, 255, 255, 255);
    }
    *head = gfx;
    return matrices;
}

static bool MarioSkin_ReverseYaw(const struct SM64MarioState* state) {
    // libsm64 exports movement yaw. Finishing a reversal turns the graphics
    // node half a turn, including the last pose after switching actions.
    if (state->animID == MARIO_SKIN_ANIM_TURNING_PART2) {
        return state->action == MARIO_SKIN_ACT_FINISH_TURNING_AROUND || state->action == MARIO_SKIN_ACT_WALKING;
    }
    if (state->animID == MARIO_SKIN_ANIM_SIDE_FLIP || state->animID == MARIO_SKIN_ANIM_SIDE_FLIP_LAND) {
        return state->action == MARIO_SKIN_ACT_SIDE_FLIP || state->action == MARIO_SKIN_ACT_SIDE_FLIP_LAND ||
               state->action == MARIO_SKIN_ACT_SIDE_FLIP_LAND_STOP ||
               (state->action == MARIO_SKIN_ACT_IDLE && state->animID == MARIO_SKIN_ANIM_SIDE_FLIP_LAND);
    }
    return false;
}

static bool MarioSkin_BuildRoot(const struct SM64MarioState* state, const struct SM64MarioGeometryBuffers* stock,
                                MarioSkinPoseMode mode, const Vec3f* origin, const MarioSkinTransform* pelvis,
                                MarioSkinTransform* root) {
    if (mode != MARIO_SKIN_MOVEMENT_YAW) {
        if (stock != NULL && MarioSkin_RecoverRoot(stock->position, stock->numTrianglesUsed, pelvis, root)) {
            // Carry libsm64's graphics offset onto the host's current draw origin.
            const float hostOrigin[] = { origin->x, origin->y, origin->z };
            for (size_t row = 0; row < 3; ++row) {
                for (size_t column = 0; column < 3; ++column) {
                    root->m[row][column] *= 0.25f;
                }
                root->m[row][3] = hostOrigin[row] + (root->m[row][3] - state->position[row]) * 0.25f;
            }
            return true;
        }
        if (mode == MARIO_SKIN_REQUIRE_GRAPHICS_ROOT) {
            return false;
        }
    }

    // The stock GeoLayout and the host each scale the model by 1/4.
    const float scale = 1.f / 16.f;
    const float facingScale = MarioSkin_ReverseYaw(state) ? -scale : scale;
    const float s = sinf(state->faceAngle) * facingScale;
    const float c = cosf(state->faceAngle) * facingScale;
    *root =
        (MarioSkinTransform){ { { c, 0.f, s, origin->x }, { 0.f, scale, 0.f, origin->y }, { -s, 0.f, c, origin->z } } };
    return true;
}

static bool MarioSkin_PackMatrix(const MarioSkinTransform* root, const MarioSkinTransform* pose, float matrix[4][4]) {
    const MarioSkinTransform world = MarioSkin_ComposeTransform(root, pose);
    for (size_t row = 0; row < 3; ++row) {
        if (!MarioSkin_CanUseTranslation(world.m[row][3])) {
            return false;
        }
        // The mesh stores positions with 16 fixed-point steps per actor unit.
        for (size_t axis = 0; axis < 3; ++axis) {
            matrix[axis][row] = world.m[row][axis] * (1.f / 16.f);
        }
        matrix[3][row] = world.m[row][3];
        matrix[row][3] = 0.f;
    }
    matrix[3][3] = 1.f;
    return true;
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

static MarioSkinTransform MarioSkin_HeldCapPose(const MarioSkinTransform* hand, bool wing) {
    // The accepted Render96 held props use distinct grips for the regular and Wing
    // hats. These transforms place the centered loose mesh against each grip.
    static const MarioSkinTransform regular = { {
        { -0.10351731f, 0.62479712f, -0.67233045f, 180.88916f },
        { 0.91756043f, 0.08664119f, -0.06075914f, 30.02890f },
        { 0.02196669f, -0.67471281f, -0.63039321f, 63.80989f },
    } };
    static const MarioSkinTransform winged = { {
        { -0.14978504f, 0.63231581f, -0.65691441f, 174.76239f },
        { 0.91143729f, 0.12233240f, -0.09006798f, 41.17816f },
        { 0.02533576f, -0.66257595f, -0.64354223f, 67.17813f },
    } };
    return MarioSkin_ComposeTransform(hand, wing ? &winged : &regular);
}

static bool MarioSkin_TryDraw(PlayState* play, const uint8_t* rom, const struct SM64MarioState* state,
                              const Vec3f* origin, const MarioSkinAppearance* appearance,
                              const struct SM64MarioGeometryBuffers* stock, const CrossoverMeshPose* renderPose) {
    MarioSkinPoseMode mode = MarioSkin_GetPoseMode(state->action, state->animID, appearance);
    if (rom == NULL || mode == MARIO_SKIN_UNSUPPORTED || !isfinite(state->faceAngle)) {
        return false;
    }

    GraphicsContext* context = play->state.gfxCtx;
    const MarioSkinVariant variant = MarioSkin_SelectBody(appearance);
    const MarioSkinVariant cap = MarioSkin_SelectLooseCap(appearance);
    if (!MarioSkin_IsAvailable(variant) || (appearance->capInHand && !MarioSkin_IsAvailable(cap)) ||
        !MarioSkin_CanSubmit(context, MARIO_SKIN_JOINT_COUNT, appearance->vanish, appearance->capInHand, false)) {
        return false;
    }

    MarioSkinTransform pose[MARIO_SKIN_JOINT_COUNT];
    // Accelerated clips can report a negative frame before their first tick.
    const int frame = state->animFrame < 0 ? 0 : state->animFrame;
    if (!MarioSkin_BuildPose(rom, MARIO_SKIN_ROM_SIZE, state->animID, frame, pose)) {
        return false;
    }
    if (appearance->capInHand && mode == MARIO_SKIN_MOVEMENT_YAW) {
        mode = MARIO_SKIN_PREFER_GRAPHICS_ROOT;
    }
    MarioSkinTransform root;
    if (!MarioSkin_BuildRoot(state, stock, mode, origin, &pose[MARIO_SKIN_PELVIS_JOINT], &root)) {
        return false;
    }

    float transforms[MARIO_SKIN_JOINT_COUNT + 1][4][4];
    for (uint32_t i = 0; i < MARIO_SKIN_JOINT_COUNT; ++i) {
        if (!MarioSkin_PackMatrix(&root, &pose[i], transforms[i])) {
            return false;
        }
    }
    const Gfx* displayList = MarioSkin_LoadOnce(variant, MARIO_SKIN_JOINT_COUNT);
    if (displayList == NULL) {
        return false;
    }

    const Gfx* heldCap = NULL;
    if (appearance->capInHand) {
        const MarioSkinTransform capPose = MarioSkin_HeldCapPose(&pose[MARIO_SKIN_RIGHT_HAND_JOINT], appearance->wing);
        if (!MarioSkin_PackMatrix(&root, &capPose, transforms[MARIO_SKIN_JOINT_COUNT])) {
            return false;
        }
        heldCap = MarioSkin_LoadOnce(cap, 1);
        if (heldCap == NULL) {
            return false;
        }
    }
    const uint8_t* eyes = NULL;
    if (sMarioSkinGeometry[variant].usesEyeFrames) {
        const uint32_t frame = (uint32_t)appearance->eyes;
        eyes = sMarioSkinEyes.frames[frame < MARIO_SKIN_EYE_FRAME_COUNT ? frame : MARIO_SKIN_EYES_OPEN];
    }
    Mtx* matrices =
        MarioSkin_Submit(context, displayList, transforms, MARIO_SKIN_JOINT_COUNT, appearance->vanish, heldCap, eyes);
    if (matrices != NULL && renderPose != NULL) {
        // Both horizontal axes contribute so ordinary banking does not change the extracted heading.
        const float headingX = root.m[0][2] - root.m[2][0];
        const float headingZ = root.m[0][0] + root.m[2][2];
        FrameInterpolation_RecordMarioSkin(renderPose, matrices, transforms, headingX, headingZ,
                                           heldCap != NULL ? cap + 1 : 0);
    }
    return matrices != NULL;
}

static bool MarioSkin_TryDrawLooseCap(PlayState* play, const Vec3f* origin, float yaw,
                                      const MarioSkinAppearance* appearance) {
    if (!isfinite(yaw) || !MarioSkin_CanUseTranslation(origin->x) || !MarioSkin_CanUseTranslation(origin->y) ||
        !MarioSkin_CanUseTranslation(origin->z)) {
        return false;
    }
    GraphicsContext* context = play->state.gfxCtx;
    const MarioSkinVariant variant = MarioSkin_SelectLooseCap(appearance);
    if (!MarioSkin_IsAvailable(variant) || !MarioSkin_CanSubmit(context, 1, appearance->vanish, false, false)) {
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
    return MarioSkin_Submit(context, displayList, transforms, 1, appearance->vanish, NULL, NULL) != NULL;
}

#endif
