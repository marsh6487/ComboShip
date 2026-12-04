#ifndef COMBO_MARIO_SKIN_ANIMATION_H
#define COMBO_MARIO_SKIN_ANIMATION_H

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MARIO_SKIN_JOINT_COUNT 20

typedef struct MarioSkinTransform {
    /* Apply to a column vector (x, y, z, 1). */
    float m[3][4];
} MarioSkinTransform;

enum {
    MARIO_SKIN_ANIMATION_BANK = 0x004EC000,
    MARIO_SKIN_BANK_HEADER_SIZE = 8,
    MARIO_SKIN_BANK_ENTRY_SIZE = 8,
    MARIO_SKIN_CLIP_HEADER_SIZE = 24,
    MARIO_SKIN_CHANNEL_COUNT = 3 + 3 * MARIO_SKIN_JOINT_COUNT,
    MARIO_SKIN_KEEP_Y = 0x08,
    MARIO_SKIN_KEEP_XZ = 0x10,
    MARIO_SKIN_NO_ROOT_TRANSLATION = 0x40,
    MARIO_SKIN_ROOT_TRANSLATION_NUMERATOR = 189,
};

static inline uint16_t MarioSkin_AnimationReadU16(const uint8_t* data) {
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

static inline int16_t MarioSkin_AnimationReadS16(const uint8_t* data) {
    const uint16_t value = MarioSkin_AnimationReadU16(data);
    return (int16_t)(value <= INT16_MAX ? (int32_t)value : (int32_t)value - 65536);
}

static inline uint32_t MarioSkin_AnimationReadU32(const uint8_t* data) {
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8) | data[3];
}

static inline float MarioSkin_AnimationAngle(int16_t binaryAngle) {
    /* libsm64 uses the top 12 bits to index its sine and cosine tables. */
    return ((uint16_t)binaryAngle >> 4) * (6.283185307179586f / 4096.0f);
}

static inline MarioSkinTransform MarioSkin_AnimationLocalTransform(const float translation[3],
                                                                   const int16_t rotation[3]) {
    const float x = MarioSkin_AnimationAngle(rotation[0]);
    const float y = MarioSkin_AnimationAngle(rotation[1]);
    const float z = MarioSkin_AnimationAngle(rotation[2]);
    const float sx = sinf(x), cx = cosf(x);
    const float sy = sinf(y), cy = cosf(y);
    const float sz = sinf(z), cz = cosf(z);

    /* Animated parts apply X, then Y, then Z, then translate. */
    MarioSkinTransform local = { {
        { cy * cz, sy * sx * cz - cx * sz, sy * cx * cz + sx * sz, translation[0] },
        { cy * sz, sy * sx * sz + cx * cz, sy * cx * sz - sx * cz, translation[1] },
        { -sy, cy * sx, cy * cx, translation[2] },
    } };
    return local;
}

static inline MarioSkinTransform MarioSkin_ComposeTransform(const MarioSkinTransform* parent,
                                                            const MarioSkinTransform* local) {
    MarioSkinTransform result;
    for (size_t row = 0; row < 3; ++row) {
        for (size_t col = 0; col < 4; ++col) {
            result.m[row][col] = parent->m[row][0] * local->m[0][col] + parent->m[row][1] * local->m[1][col] +
                                 parent->m[row][2] * local->m[2][col];
        }
        result.m[row][3] += parent->m[row][3];
    }
    return result;
}

/*
 * Sample one exported libsm64 frame from a big-endian US SM64 ROM. Matrices
 * are in character space, in the native units of the Render96 actor. The host
 * supplies the geometry scale, facing angle, and world translation.
 */
static inline bool MarioSkin_BuildPose(const uint8_t* rom, size_t romSize, int animationId, int frame,
                                       MarioSkinTransform pose[MARIO_SKIN_JOINT_COUNT]) {
    /* Depth-first order in Mario's body GeoLayout. Wings use procedural nodes. */
    static const struct {
        int8_t parent;
        int16_t offset[3];
    } joints[MARIO_SKIN_JOINT_COUNT] = {
        { -1, { 0, 0, 0 } },    /* Motion root */
        { 0, { 0, 0, 0 } },     /* Pelvis */
        { 1, { 68, 0, 0 } },    /* Torso */
        { 2, { 87, 0, 0 } },    /* Head */
        { 2, { 67, -10, 79 } }, /* Left shoulder */
        { 4, { 0, 0, 0 } },      { 5, { 65, 0, 0 } },  { 6, { 60, 0, 0 } },
        { 2, { 68, -10, -79 } }, /* Right shoulder */
        { 8, { 0, 0, 0 } },      { 9, { 65, 0, 0 } },  { 10, { 60, 0, 0 } },
        { 1, { 13, -8, 42 } }, /* Left hip */
        { 12, { 0, 0, 0 } },     { 13, { 89, 0, 0 } }, { 14, { 67, 0, 0 } },
        { 1, { 13, -8, -42 } }, /* Right hip */
        { 16, { 0, 0, 0 } },     { 17, { 89, 0, 0 } }, { 18, { 67, 0, 0 } },
    };

    if (rom == NULL || pose == NULL || animationId < 0 || frame < 0 || frame > INT16_MAX ||
        romSize < MARIO_SKIN_ANIMATION_BANK + MARIO_SKIN_BANK_HEADER_SIZE) {
        return false;
    }

    const uint8_t* bank = rom + MARIO_SKIN_ANIMATION_BANK;
    const size_t bankSize = romSize - MARIO_SKIN_ANIMATION_BANK;
    const size_t clipCount = MarioSkin_AnimationReadU32(bank);
    if (clipCount > (bankSize - MARIO_SKIN_BANK_HEADER_SIZE) / MARIO_SKIN_BANK_ENTRY_SIZE ||
        (size_t)animationId >= clipCount) {
        return false;
    }

    const uint8_t* entry = bank + MARIO_SKIN_BANK_HEADER_SIZE + (size_t)animationId * MARIO_SKIN_BANK_ENTRY_SIZE;
    const size_t clipOffset = MarioSkin_AnimationReadU32(entry);
    const size_t clipSize = MarioSkin_AnimationReadU32(entry + 4);
    const size_t tableEnd = MARIO_SKIN_BANK_HEADER_SIZE + clipCount * MARIO_SKIN_BANK_ENTRY_SIZE;
    if (clipOffset < tableEnd || clipOffset > bankSize || clipSize < MARIO_SKIN_CLIP_HEADER_SIZE ||
        clipSize > bankSize - clipOffset) {
        return false;
    }

    const uint8_t* clip = bank + clipOffset;
    const uint16_t flags = MarioSkin_AnimationReadU16(clip);
    const int16_t divisor = MarioSkin_AnimationReadS16(clip + 2);
    const size_t valuesOffset = MarioSkin_AnimationReadU32(clip + 12);
    const size_t indicesOffset = MarioSkin_AnimationReadU32(clip + 16);
    const size_t endOffset = MarioSkin_AnimationReadU32(clip + 20);
    if (indicesOffset < MARIO_SKIN_CLIP_HEADER_SIZE || indicesOffset > valuesOffset || valuesOffset >= endOffset ||
        endOffset > clipSize || (indicesOffset | valuesOffset | endOffset) % 2 != 0 ||
        valuesOffset - indicesOffset < MARIO_SKIN_CHANNEL_COUNT * 4) {
        return false;
    }

    /* Root flags suppress axes already applied to Mario's position by gameplay. */
    unsigned int rootAxes = 7;
    if ((flags & MARIO_SKIN_KEEP_Y) != 0) {
        rootAxes = 2;
    } else if ((flags & MARIO_SKIN_KEEP_XZ) != 0) {
        rootAxes = 5;
    } else if ((flags & MARIO_SKIN_NO_ROOT_TRANSLATION) != 0) {
        rootAxes = 0;
    }

    int16_t channels[MARIO_SKIN_CHANNEL_COUNT] = { 0 };
    const size_t valueCount = (endOffset - valuesOffset) / 2;
    for (size_t i = 0; i < MARIO_SKIN_CHANNEL_COUNT; ++i) {
        if (i < 3 && (rootAxes & (1u << i)) == 0) {
            continue;
        }
        const uint8_t* track = clip + indicesOffset + i * 4;
        const size_t keyCount = MarioSkin_AnimationReadU16(track);
        const size_t firstKey = MarioSkin_AnimationReadU16(track + 2);
        if (keyCount == 0 || firstKey >= valueCount || keyCount > valueCount - firstKey) {
            return false;
        }
        const size_t key = (size_t)frame < keyCount ? (size_t)frame : keyCount - 1;
        channels[i] = MarioSkin_AnimationReadS16(clip + valuesOffset + (firstKey + key) * 2);
    }

    const float rootScale = divisor == 0 ? 1.0f : (float)MARIO_SKIN_ROOT_TRANSLATION_NUMERATOR / divisor;
    for (size_t i = 0; i < MARIO_SKIN_JOINT_COUNT; ++i) {
        float translation[3] = { (float)joints[i].offset[0], (float)joints[i].offset[1], (float)joints[i].offset[2] };
        if (joints[i].parent < 0) {
            for (size_t axis = 0; axis < 3; ++axis) {
                translation[axis] += channels[axis] * rootScale;
            }
        }
        const MarioSkinTransform local = MarioSkin_AnimationLocalTransform(translation, channels + 3 + i * 3);
        if (joints[i].parent < 0) {
            pose[i] = local;
            continue;
        }
        pose[i] = MarioSkin_ComposeTransform(&pose[joints[i].parent], &local);
    }
    return true;
}

#endif
