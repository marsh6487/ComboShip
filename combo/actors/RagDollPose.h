#pragma once

// Native pose helpers. Offsets are evaluated on draw copies of the normal animation.
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "../render/EnemyDeathEffects.h"
#include <libultraship/bridge/consolevariablebridge.h>

enum { RAG_DOLL_MAX_JOINTS = 12, RAG_DOLL_X = 0, RAG_DOLL_Z = 1 };

typedef struct {
    uint8_t limb;
    uint8_t axis;
    int8_t swing;
} RagDollJoint;

typedef struct {
    float angle[RAG_DOLL_MAX_JOINTS];
    float speed[RAG_DOLL_MAX_JOINTS];
    int16_t previousPose[RAG_DOLL_MAX_JOINTS];
    uint32_t frame;
    uint32_t start;
    float fallSpeed;
    uint8_t active;
    uint8_t grounded;
} RagDollState;

static inline float RagDoll_Clamp(float value, float low, float high) {
    return fminf(fmaxf(value, low), high);
}

static inline int16_t RagDoll_Axis(Vec3s rotation, uint8_t axis) {
    return axis == RAG_DOLL_X ? rotation.x : rotation.z;
}

static inline void RagDoll_Add(Vec3s* rotation, uint8_t axis, float value) {
    int16_t* angle = axis == RAG_DOLL_X ? &rotation->x : &rotation->z;
    *angle = (int16_t)((uint16_t)*angle + (uint16_t)(int16_t)value);
}

/* The normal rig solves the root and floor position. Each selected child rotates
 * on a bounded hinge, losing momentum on ground contact rather than continuing
 * its authored swing. Animation changes impart inertia without writing to it. */
static inline void RagDoll_Step(RagDollState* state, uint32_t frame, const Vec3s* pose, const RagDollJoint* profile,
                                size_t count, int onGround, float downSpeed, float side, float strength) {
    float fall = RagDoll_Clamp(-downSpeed, 0.f, 26.f);
    if (!state->active || frame - state->frame > 1) {
        memset(state, 0, sizeof(*state));
        state->active = 1;
        state->frame = frame - 1;
        state->start = frame;
        state->grounded = onGround != 0;
        state->fallSpeed = fall;
        for (size_t i = 0; i < count; ++i) {
            state->previousPose[i] = RagDoll_Axis(pose[profile[i].limb], profile[i].axis);
            state->speed[i] = profile[i].swing * (3.5f + 0.10f * fall) * strength;
        }
    }
    if (state->frame == frame)
        return;
    const float impact = onGround && !state->grounded ? state->fallSpeed : 0.f;
    const float damping = onGround ? 0.61f : 0.79f;
    const float restoring = onGround ? 0.24f : 0.16f;
    for (size_t i = 0; i < count; ++i) {
        const RagDollJoint* joint = &profile[i];
        const int16_t authored = RagDoll_Axis(pose[joint->limb], joint->axis);
        const int16_t change = (int16_t)((uint16_t)authored - (uint16_t)state->previousPose[i]);
        state->previousPose[i] = authored;
        const float limit = strength * (onGround ? 2500.f : 4200.f);
        // Air flow gives loose limbs a different drive as the actor falls.
        const float airLoad = onGround ? 0.f : fall * 0.67f * sinf((frame - state->start) * 0.31f + i * 0.73f);
        const float target = joint->swing * (onGround ? 11.f : 23.f + airLoad) * strength + side * strength * 250.f;
        state->speed[i] =
            (state->speed[i] + (target - state->angle[i]) * restoring -
             RagDoll_Clamp(change * 0.23f, -560.f, 560.f) * strength - impact * joint->swing * 0.15f * strength) *
            damping;
        const float proposed = state->angle[i] + state->speed[i];
        state->angle[i] = RagDoll_Clamp(proposed, -limit, limit);
        if (proposed != state->angle[i])
            state->speed[i] = 0.f;
    }
    state->frame = frame;
    state->grounded = onGround != 0;
    state->fallSpeed = fall;
}

static inline Vec3s* RagDoll_EnemyPose(PlayState* play, Actor* actor, RagDollState* state, Vec3s* native, Vec3s* copy,
                                       size_t limbCount, const RagDollJoint* profile, size_t hinges, int dying) {
    if (!dying || !CVarGetInteger(RAG_DOLL_CVAR, 0) || !native || hinges > RAG_DOLL_MAX_JOINTS) {
        state->active = 0;
        return native;
    }
    for (size_t i = 0; i < hinges; ++i) {
        if (profile[i].limb >= limbCount)
            return native;
    }
    float side = Math_SinS((int16_t)((uint16_t)actor->world.rot.y - (uint16_t)actor->shape.rot.y));
    RagDoll_Step(state, play->gameplayFrames, native, profile, hinges, actor->bgCheckFlags & BGCHECKFLAG_GROUND,
                 actor->velocity.y, side, 1.f);
    memcpy(copy, native, limbCount * sizeof(*copy));
    for (size_t i = 0; i < hinges; ++i)
        RagDoll_Add(&copy[profile[i].limb], profile[i].axis, state->angle[i]);
    return copy;
}

static inline int RagDoll_LinkFalling(int defaultFall, int onGround, float distance, float velocity, int voidOut) {
    return voidOut || (defaultFall && !onGround && distance >= 220.f && velocity < -6.f);
}
