#ifndef COMBO_BANJO_HD_MOTION_H
#define COMBO_BANJO_HD_MOTION_H

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "BanjoActions.h"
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
    POSE_ROLL,
    POSE_CARRY_IDLE,
    POSE_CARRY_WALK,
    POSE_CARRY_THROW,
    POSE_FLAP_ENTER,
    POSE_FLAP,
    POSE_FLIP_ENTER,
    POSE_FLIP_HOLD,
    POSE_FLIP_EXIT,
    POSE_FLIP_LAND_TUCKED,
    POSE_DOOR_LEFT,
    POSE_DOOR_RIGHT,
    POSE_PRESENT_ITEM,
    POSE_HD_COUNT,
    POSE_ROM_FLIGHT = POSE_HD_COUNT,
    POSE_ROM_DART_WINDUP,
    POSE_ROM_DART,
    POSE_ROM_TROT_IDLE,
    POSE_COUNT,
} BanjoPose;

enum {
    BANJO_HD_HEADER_BYTES = 8,
    BANJO_HD_UV_BYTES = 4,
    BANJO_HD_VERTEX_BYTES = 10,
    BANJO_HD_POSITION_PRECISION = 4096,
};

#define BANJO_HD_TROT_CONTACT_PHASE 0.2781f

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

typedef struct {
    float height;
    float crouch;
    float leanSin;
    float leanCos;
    float tuck;
    float pitchSin;
    float pitchCos;
} BanjoActionMotion;

typedef struct {
    float amount;
    float reach;
    float turn;
    float extension;
} BanjoPeck;

static inline float BanjoActionEase(float phase) {
    const float t = fminf(fmaxf(phase, 0.0f), 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline bool BanjoActionUsesWings(BanjoActionPose action) {
    return action == BANJO_ACTION_FLAP || action == BANJO_ACTION_FLAP_ENTER || action == BANJO_ACTION_FLIGHT ||
           action == BANJO_ACTION_DART;
}

static inline bool BanjoActionIsCarry(BanjoActionPose action) {
    return action >= BANJO_ACTION_CARRY_LIFT && action <= BANJO_ACTION_CARRY_DROP;
}

static inline bool BanjoActionIsCarryTransfer(BanjoActionPose action) {
    return action == BANJO_ACTION_CARRY_LIFT || action == BANJO_ACTION_CARRY_DROP;
}

static inline bool BanjoPoseIsCarry(BanjoPose pose) {
    return pose >= POSE_CARRY_IDLE && pose <= POSE_CARRY_THROW;
}

static inline bool BanjoPoseIsNativeAir(BanjoPose pose) {
    return (pose >= POSE_FLAP_ENTER && pose <= POSE_FLIP_LAND_TUCKED) ||
           (pose >= POSE_ROM_FLIGHT && pose <= POSE_ROM_DART);
}

static inline float BanjoInteractionPhase(float frame, float end) {
    return fminf(fmaxf(frame / fmaxf(end, 1.0f), 0.0f), 1.0f);
}

static inline bool BanjoActionIsDoor(BanjoActionPose action) {
    return action == BANJO_ACTION_DOOR_LEFT || action == BANJO_ACTION_DOOR_RIGHT;
}

// The native Jiggy performance lifts the reward before the swallow.
static inline float BanjoItemJigPhase(float phase) {
    return 0.08f + 0.56f * BanjoActionEase(phase);
}

static inline BanjoPose BanjoHdMissingActionClipPose(BanjoPose pose, BanjoActionPose action, bool hasWingLayout) {
    if (pose == POSE_ROLL) {
        return POSE_JUMP;
    }
    if (BanjoPoseIsNativeAir(pose)) {
        return hasWingLayout && BanjoActionUsesWings(action) ? POSE_TROT : POSE_JUMP;
    }
    if (pose == POSE_PRESENT_ITEM) {
        return POSE_JUMP;
    }
    if (BanjoActionIsDoor(action)) {
        return POSE_WALK;
    }
    return pose;
}

static inline bool BanjoActionAnchorsToGround(BanjoActionPose action) {
    return action == BANJO_ACTION_ROLL || action == BANJO_ACTION_CROUCH || action == BANJO_ACTION_EGG ||
           action == BANJO_ACTION_EGG_FORWARD || action == BANJO_ACTION_POUND_IMPACT ||
           action == BANJO_ACTION_POUND_LAND || BanjoActions_IsFlipLanding(action) ||
           action == BANJO_ACTION_PRESENT_ITEM;
}

static inline BanjoPose BanjoActionBasePose(BanjoActionPose action) {
    switch (action) {
        case BANJO_ACTION_ROLL:
            return POSE_ROLL;
        case BANJO_ACTION_JUMP:
        case BANJO_ACTION_POUND:
        case BANJO_ACTION_POUND_IMPACT:
        case BANJO_ACTION_POUND_REBOUND:
        case BANJO_ACTION_POUND_LAND:
            return POSE_JUMP;
        case BANJO_ACTION_FLIGHT:
        case BANJO_ACTION_DART:
            return POSE_FALL;
        case BANJO_ACTION_CARRY_LIFT:
        case BANJO_ACTION_CARRY_DROP:
        case BANJO_ACTION_CARRY_IDLE:
            return POSE_CARRY_IDLE;
        case BANJO_ACTION_CARRY_WALK:
            return POSE_CARRY_WALK;
        case BANJO_ACTION_CARRY_THROW:
            return POSE_CARRY_THROW;
        case BANJO_ACTION_FLAP_ENTER:
            return POSE_FLAP_ENTER;
        case BANJO_ACTION_FLAP:
            return POSE_FLAP;
        case BANJO_ACTION_FLIP_ENTER:
        case BANJO_ACTION_FLIP_LAND:
            return POSE_FLIP_ENTER;
        case BANJO_ACTION_FLIP_HOLD:
            return POSE_FLIP_HOLD;
        case BANJO_ACTION_FLIP_EXIT:
            return POSE_FLIP_EXIT;
        case BANJO_ACTION_FLIP_LAND_TUCKED:
            return POSE_FLIP_LAND_TUCKED;
        case BANJO_ACTION_DOOR_LEFT:
            return POSE_DOOR_LEFT;
        case BANJO_ACTION_DOOR_RIGHT:
            return POSE_DOOR_RIGHT;
        case BANJO_ACTION_PRESENT_ITEM:
            return POSE_PRESENT_ITEM;
        default:
            return POSE_IDLE;
    }
}

static inline float BanjoActionPulse(float phase) {
    return BanjoActionEase(1.0f - fabsf(2.0f * phase - 1.0f));
}

static inline float BanjoActionHandsCoverHead(BanjoActionPose action, float phase) {
    if (action == BANJO_ACTION_CROUCH) {
        return BanjoActionEase(phase);
    }
    if (action == BANJO_ACTION_EGG_FORWARD || action == BANJO_ACTION_EGG) {
        // Lower Banjo's hands before the release and return them to the crouch as Kazooie settles.
        return 1.0f - BanjoActionEase(phase / 0.26f) + BanjoActionEase((phase - 0.66f) / 0.34f);
    }
    return 0.0f;
}

static inline BanjoPeck BanjoActionPeck(float phase) {
    const float amount = BanjoActionPulse(phase);
    return (BanjoPeck){ amount, BanjoActionEase(amount / 0.72f), BanjoActionEase(amount / 0.63f),
                        BanjoActionEase((amount - 0.27f) / 0.73f) };
}

static inline float BanjoFlipBodyPhase(BanjoActionPose action, float phase) {
    const float reach = 0.67f;
    switch (action) {
        case BANJO_ACTION_FLIP_ENTER: {
            // The jump clip already has skinned coils, reaches and knee bends.
            const float keys[][2] = {
                { 0.0f, 0.14f },  { BANJO_FLIP_LAUNCH_PHASE, 0.39f }, { 0.31f, reach }, { 0.48f, 0.24f },
                { 0.63f, 0.51f }, { BANJO_FLIP_HOLD_PHASE, reach },
            };
            for (size_t i = 1; i < sizeof(keys) / sizeof(keys[0]); ++i) {
                if (phase <= keys[i][0]) {
                    const float t = BanjoActionEase((phase - keys[i - 1][0]) / (keys[i][0] - keys[i - 1][0]));
                    return keys[i - 1][1] + (keys[i][1] - keys[i - 1][1]) * t;
                }
            }
            return reach;
        }
        case BANJO_ACTION_FLIP_HOLD:
            return reach + 0.02f * BanjoActionPulse(phase);
        case BANJO_ACTION_FLIP_EXIT:
            return reach + (0.80f - reach) * BanjoActionEase(phase / 0.45f);
        case BANJO_ACTION_FLIP_LAND:
        case BANJO_ACTION_FLIP_LAND_TUCKED: {
            const float contact = (phase - BANJO_FLIP_LAND_START_PHASE) / (1.0f - BANJO_FLIP_LAND_START_PHASE);
            return 0.79f + 0.21f * BanjoActionEase(contact);
        }
        default:
            return 0.0f;
    }
}

static inline float BanjoActionClipPhase(BanjoPose pose, BanjoActionPose action, float phase) {
    if (action == BANJO_ACTION_PRESENT_ITEM) {
        // Older HD archives still have the skinned reach from the jump.
        return pose == POSE_JUMP ? 0.46f + 0.21f * BanjoActionEase(phase) : phase;
    }
    if (BanjoActionIsDoor(action)) {
        return phase;
    }
    if (BanjoPoseIsCarry(pose)) {
        return BanjoActionIsCarryTransfer(action) ? 0.0f : fminf(fmaxf(phase, 0.0f), 1.0f);
    }
    if (BanjoPoseIsNativeAir(pose)) {
        if (pose == POSE_FLIP_LAND_TUCKED) {
            // This HD packet contains only the tucked recovery subrange of 0x4B.
            phase = (phase - BANJO_FLIP_LAND_START_PHASE) / (1.0f - BANJO_FLIP_LAND_START_PHASE);
        }
        return fminf(fmaxf(phase, 0.0f), 1.0f);
    }
    // The jump controller already selects the original clip's launch, airborne, and landing ranges.
    if (pose == POSE_ROLL || (pose == POSE_JUMP && action == BANJO_ACTION_JUMP)) {
        return fminf(fmaxf(phase, 0.0f), 1.0f);
    }
    if (pose == POSE_TROT) {
        return BANJO_HD_TROT_CONTACT_PHASE;
    }
    if (pose == POSE_JUMP && BanjoActions_IsFlip(action)) {
        return BanjoFlipBodyPhase(action, phase);
    }
    switch (action) {
        case BANJO_ACTION_ROLL:
            // The fallback uses the jump's flexed legs during the generated tuck.
            return 0.20f * BanjoActionPulse(phase);
        case BANJO_ACTION_FLAP:
        case BANJO_ACTION_FLAP_ENTER:
            return 0.22f + 0.10f * BanjoActionPulse(phase);
        case BANJO_ACTION_FLIGHT:
            return 0.16f;
        case BANJO_ACTION_DART:
            return 0.27f;
        case BANJO_ACTION_POUND:
            return 0.14f + 0.10f * BanjoActionEase(phase * 2.0f);
        case BANJO_ACTION_POUND_IMPACT:
        case BANJO_ACTION_POUND_REBOUND:
            return 0.09f + 0.15f * (1.0f - BanjoActionEase(phase));
        case BANJO_ACTION_POUND_LAND:
            return 0.09f * (1.0f - BanjoActionEase(phase));
        default:
            return 0.0f;
    }
}

static inline float BanjoCarryLoopAdvance(BanjoActionPose action, float phase, float speed, float seconds) {
    // bscarry maps 30..300 BK units/s to periods of 0.84..0.40 s.
    // At world scale .4 and 20 native updates/s these are .6..6 host units/update.
    const float t = fminf(fmaxf((speed - 0.6f) / 5.4f, 0.0f), 1.0f);
    const float duration = action == BANJO_ACTION_CARRY_WALK ? 0.84f - 0.44f * t : 1.2f;
    return fmodf(phase + seconds / duration, 1.0f);
}

static inline float BanjoActionWingFlap(BanjoActionPose action, float phase) {
    if (action == BANJO_ACTION_FLAP || action == BANJO_ACTION_FLAP_ENTER) {
        return 0.16f + 0.51f * cosf(12.56637061f * phase);
    }
    if (action == BANJO_ACTION_FLIGHT) {
        return 0.12f + 0.45f * cosf(6.28318531f * phase);
    }
    return 0.12f - 0.30f * BanjoActionPulse(phase);
}

static inline BanjoActionMotion BanjoActionGetMotion(BanjoActionPose action, float phase, float height) {
    const float crouchLean = 1.02f;
    float tuck = 0.0f;
    float pitch = 0.0f;
    float crouch = 0.0f;
    float lean = 0.0f;
    switch (action) {
        case BANJO_ACTION_ROLL:
            tuck = BanjoActionEase(phase * 4.0f) * BanjoActionEase((1.0f - phase) * 4.0f);
            crouch = tuck;
            lean = 0.46f * tuck;
            pitch = 6.28318531f * BanjoActionEase(phase);
            break;
        case BANJO_ACTION_CROUCH:
        case BANJO_ACTION_EGG_FORWARD:
            // Fold the chest over the knees and hold it there through the shot.
            crouch = action == BANJO_ACTION_CROUCH ? BanjoActionEase(phase) : 1.0f;
            lean = crouchLean * crouch;
            break;
        case BANJO_ACTION_EGG:
            crouch = 1.0f;
            lean = crouchLean - 0.12f * BanjoActionPulse(phase);
            break;
        case BANJO_ACTION_FLAP:
        case BANJO_ACTION_FLAP_ENTER:
            pitch = 0.19f - 0.18f * BanjoActionWingFlap(action, phase);
            crouch = 0.22f;
            break;
        case BANJO_ACTION_FLIP_ENTER: {
            const float turn = (phase - BANJO_FLIP_LAUNCH_PHASE) / (BANJO_FLIP_HOLD_PHASE - BANJO_FLIP_LAUNCH_PHASE);
            const float coil = 1.0f - BanjoActionEase(phase / BANJO_FLIP_LAUNCH_PHASE);
            pitch = -6.28318531f * BanjoActionEase(turn);
            tuck = 0.68f * BanjoActionPulse(turn);
            crouch = tuck + 0.78f * coil;
            lean = 0.52f * coil;
            break;
        }
        case BANJO_ACTION_FLIP_LAND:
        case BANJO_ACTION_FLIP_LAND_TUCKED:
            crouch =
                0.45f * BanjoActionPulse((phase - BANJO_FLIP_LAND_START_PHASE) / (1.0f - BANJO_FLIP_LAND_START_PHASE));
            lean = 0.48f * crouch;
            break;
        case BANJO_ACTION_FLIGHT:
            // The deployed carry pose already points Kazooie's beak down slightly.
            pitch = -0.15f + 0.05f * BanjoActionWingFlap(action, phase);
            crouch = 0.29f;
            break;
        case BANJO_ACTION_DART:
            tuck = 0.50f * BanjoActionPulse(phase);
            crouch = 0.30f + 0.29f * tuck;
            pitch = -0.15f + 0.40f * tuck;
            break;
        case BANJO_ACTION_POUND:
            tuck = 0.65f * BanjoActionEase(phase * 2.0f);
            crouch = tuck;
            pitch = 2.75f * tuck;
            break;
        case BANJO_ACTION_POUND_IMPACT:
        case BANJO_ACTION_POUND_REBOUND:
        case BANJO_ACTION_POUND_LAND: {
            const float release = 1.0f - BanjoActionEase(phase);
            crouch = action == BANJO_ACTION_POUND_LAND ? 0.35f * release : 0.35f + 0.59f * release;
            lean = 0.55f * crouch;
            pitch = 0.36f * crouch;
            break;
        }
        default:
            break;
    }

    return (BanjoActionMotion){ height, crouch, sinf(lean), cosf(lean), tuck, sinf(pitch), cosf(pitch) };
}

// The HD pack supplies posed vertices rather than a skeleton. Apply the same
// continuous fold to the existing pose in each renderer, including its eyelids.
static inline void BanjoActionPoseVertex(const BanjoActionMotion* motion, float point[3]) {
    const float hip = motion->height * 0.42f;
    const float leg = fminf(fmaxf(point[1] / hip, 0.0f), 1.0f);
    const float aboveHip = point[1] - hip;
    const float lean = BanjoActionEase(aboveHip / (motion->height * 0.17f));
    const float drop = 0.48f * motion->crouch * hip;
    const float pelvis = hip - drop;
    const float knees = 0.44f * motion->height * motion->crouch * leg * (1.0f - leg);
    const float y = point[1] - drop * leg + lean * (aboveHip * (motion->leanCos - 1.0f) - point[2] * motion->leanSin);
    const float z = point[2] + knees + lean * (aboveHip * motion->leanSin + point[2] * (motion->leanCos - 1.0f));
    const float tuckY = (y - pelvis) * (1.0f - 0.26f * motion->tuck);
    const float tuckZ = z * (1.0f - 0.12f * motion->tuck);

    point[0] *= 1.0f - 0.08f * motion->tuck;
    point[1] = pelvis + tuckY * motion->pitchCos - tuckZ * motion->pitchSin;
    point[2] = tuckY * motion->pitchSin + tuckZ * motion->pitchCos;
}

static inline void BanjoActionPoseWing(float height, float sine, float cosine, float sweep, float point[3]) {
    const float lateral = fabsf(point[0]);
    const float span = lateral - 0.15f * height;
    // Keep shoulder and neck still while smoothly rotating the outer feathers.
    const float weight = BanjoActionEase(span / (0.23f * height));
    const float rise = point[1] - 0.71f * height;
    const float dx = span * ((1.16f - 0.75f * sweep) * cosine - 1.0f) - rise * sine;
    const float dy = span * sine + rise * (cosine - 1.0f);
    point[0] = copysignf(lateral + dx * weight, point[0]);
    point[1] += dy * weight;
    point[2] -= 0.92f * span * sweep * weight;
}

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

static inline bool BanjoHdReadCarrySocket(BanjoHdClip* socket, const uint8_t* bytes, size_t size, uint32_t sampleCount,
                                          const uint8_t* last) {
    BanjoHdClip clip;
    if (!BanjoHdReadClip(&clip, bytes, size, 1) || clip.count != sampleCount ||
        (last != NULL &&
         memcmp(clip.samples + (clip.count - 1) * BANJO_HD_VERTEX_BYTES, last, BANJO_HD_VERTEX_BYTES) != 0)) {
        return false;
    }
    *socket = clip;
    return true;
}

static inline bool BanjoHdClipMatchesEndpoints(const BanjoHdClip* clip, uint32_t vertexCount, const uint8_t* first,
                                               const uint8_t* last) {
    const size_t stride = (size_t)vertexCount * BANJO_HD_VERTEX_BYTES;
    return memcmp(clip->samples, first, stride) == 0 &&
           (last == NULL || memcmp(clip->samples + (clip->count - 1) * stride, last, stride) == 0);
}

static inline BanjoHdSample BanjoHdSampleClip(const BanjoHdClip* clip, uint32_t vertexCount, float phase) {
    const float frame = fminf(fmaxf(phase, 0.0f), 1.0f) * (clip->count - 1);
    const uint32_t a = (uint32_t)frame;
    const uint32_t b = a + 1 < clip->count ? a + 1 : a;
    const size_t stride = (size_t)vertexCount * BANJO_HD_VERTEX_BYTES;
    return (BanjoHdSample){ clip->samples + a * stride, clip->samples + b * stride, frame - a };
}

static inline BanjoPose BanjoHdSelectPose(BanjoPose original, bool holdTalon) {
    return original <= POSE_RUN && holdTalon ? POSE_TROT : original;
}

static inline bool BanjoGaitCrossedContact(BanjoPose pose, bool hd, float previous, float current) {
    float first;
    if (pose == POSE_TROT) {
        first = BANJO_HD_TROT_CONTACT_PHASE;
    } else if (pose == POSE_CARRY_WALK) {
        first = 0.4f; // Native bscarry step hooks at .4 and .9.
    } else if (pose == POSE_WALK || pose == POSE_RUN) {
        // Normalized contact phases from the loaded walk/run clips' sole strikes.
        first = hd ? 0.46f : 0.45f;
        if (pose == POSE_RUN) {
            first += 0.015f;
        }
    } else {
        return false;
    }

    const float second = first + 0.5f;
    if (current < previous) {
        return previous < second || current >= first;
    }
    return (previous < first && current >= first) || (previous < second && current >= second);
}

static inline float BanjoHdAdvance(BanjoPose pose, float phase, float speed, float tickUnits) {
    if (pose == POSE_ROLL || BanjoPoseIsCarry(pose) || BanjoPoseIsNativeAir(pose)) {
        return phase;
    }
    static const float span[] = { 110.0f, 120.0f, 120.0f, 45.0f, 14.0f, 40.0f, 92.0f, 60.0f };
    float step = tickUnits * 0.5f;
    if (pose == POSE_TROT) {
        if (speed <= 0.15f) {
            return BANJO_HD_TROT_CONTACT_PHASE;
        }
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
