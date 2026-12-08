#ifndef COMBO_BANJO_HD_MOTION_H
#define COMBO_BANJO_HD_MOTION_H

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "BanjoHdArchive.h"

typedef enum {
    POSE_IDLE,
    POSE_WALK,
    POSE_RUN,
    POSE_JUMP,
    POSE_FALL,
    POSE_SWIM,
    POSE_TREAD,
    POSE_TROT,
    POSE_COUNT,
} BanjoPose;

enum {
    BANJO_HD_HEADER_BYTES = 8,
    BANJO_HD_UV_BYTES = 4,
    BANJO_HD_VERTEX_BYTES = 10,
    BANJO_HD_POSITION_PRECISION = 4096,
};

typedef struct {
    const uint8_t* uvs;
    uint32_t count;
} BanjoHdMesh;

typedef struct {
    const uint8_t* samples;
    uint32_t count;
} BanjoHdClip;

typedef struct {
    const uint8_t* a;
    const uint8_t* b;
    float blend;
} BanjoHdSample;

static inline uint32_t BanjoHdU32(const uint8_t* bytes) {
    return bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static inline int16_t BanjoHdS16(const uint8_t* bytes) {
    return (int16_t)(bytes[0] | (uint16_t)bytes[1] << 8);
}

static inline bool BanjoHdReadMesh(BanjoHdMesh* mesh, const uint8_t* bytes, size_t size) {
    if (bytes == NULL || size < BANJO_HD_HEADER_BYTES || memcmp(bytes, "BHD1", 4) != 0) {
        return false;
    }
    const uint32_t count = BanjoHdU32(bytes + 4);
    if (count == 0 || count > BANJO_HD_MAX_VERTICES || size != BANJO_HD_HEADER_BYTES + count * BANJO_HD_UV_BYTES) {
        return false;
    }
    *mesh = (BanjoHdMesh){ bytes + BANJO_HD_HEADER_BYTES, count };
    return true;
}

static inline bool BanjoHdReadClip(BanjoHdClip* clip, const uint8_t* bytes, size_t size, uint32_t vertexCount) {
    if (bytes == NULL || size < BANJO_HD_HEADER_BYTES || vertexCount == 0 || vertexCount > BANJO_HD_MAX_VERTICES) {
        return false;
    }
    const uint32_t samples = BanjoHdU32(bytes);
    if (samples < 2 || samples > BANJO_HD_MAX_SAMPLES || BanjoHdU32(bytes + 4) != vertexCount ||
        size != BANJO_HD_HEADER_BYTES + (size_t)samples * vertexCount * BANJO_HD_VERTEX_BYTES) {
        return false;
    }
    *clip = (BanjoHdClip){ bytes + BANJO_HD_HEADER_BYTES, samples };
    return true;
}

static inline BanjoHdSample BanjoHdSampleClip(const BanjoHdClip* clip, uint32_t vertexCount, float phase) {
    const float frame = fminf(fmaxf(phase, 0.0f), 1.0f) * (clip->count - 1);
    const uint32_t a = (uint32_t)frame;
    const uint32_t b = a + 1 < clip->count ? a + 1 : a;
    const size_t stride = (size_t)vertexCount * BANJO_HD_VERTEX_BYTES;
    return (BanjoHdSample){ clip->samples + a * stride, clip->samples + b * stride, frame - a };
}

static inline BanjoPose BanjoHdSelectPose(BanjoPose original, bool holdTalon) {
    return original == POSE_RUN && holdTalon ? POSE_TROT : original;
}

static inline float BanjoHdAdvance(BanjoPose pose, float phase, float speed, float tickUnits) {
    static const float span[] = { 110.0f, 120.0f, 120.0f, 45.0f, 14.0f, 40.0f, 92.0f, 60.0f };
    float step = tickUnits * 0.5f;
    if (pose == POSE_TROT) {
        // The original trot varies from .56 to .34 seconds. A speed of six
        // keeps the half-second cadence shown in the approved review.
        const float seconds = fminf(.56f, fmaxf(.34f, 3.0f / fmaxf(speed, .01f)));
        step = span[POSE_TROT] * tickUnits / (60.0f * seconds);
    } else if (pose == POSE_WALK || pose == POSE_RUN) {
        step = speed * (pose == POSE_WALK ? 3.0f : 1.5f) * tickUnits / 3.0f;
    }
    phase += step / span[pose];
    return pose == POSE_JUMP ? fminf(phase, 1.0f) : fmodf(phase, 1.0f);
}

static inline uint8_t BanjoHdBlinkAt(uint32_t clock, uint32_t cue) {
    static const uint8_t stages[] = { 1, 2, 3, 3, 2, 1 };
    const uint32_t elapsed = clock - cue;
    return elapsed < sizeof(stages) ? stages[elapsed] : 0;
}

static inline uint8_t BanjoHdBlink(BanjoPose pose, uint32_t ticks60, bool kazooie) {
    const uint32_t period = kazooie ? 127 : 113;
    const uint32_t clock = ((uint64_t)ticks60 * 2 / 5) % period; // 60 Hz clock to the rig's 24 fps stages.
    switch (pose) {
        case POSE_IDLE:
            return BanjoHdBlinkAt(clock, kazooie ? 32 : 20) | BanjoHdBlinkAt(clock, kazooie ? 73 : 60);
        case POSE_TROT:
            return BanjoHdBlinkAt(clock, kazooie ? 28 : 12);
        default:
            return BanjoHdBlinkAt(clock, kazooie ? 33 : 14);
    }
}

#endif
