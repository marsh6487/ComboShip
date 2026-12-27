#pragma once

#include <stdbool.h>
#include <stdint.h>

// Shared logic-clock and attack edge detector. Game hosts send only value
// packets; a scene/room/owner change invalidates all previous action history.
typedef struct {
    const void* owner;
    int scene, room;
    uint32_t lastFrame, ticks60, pulseTick;
    uint8_t pulseStrength;
    bool valid, melee, charging;
} FieldFogHostState;

static inline void FieldFogHost_Reset(FieldFogHostState* state) {
    *state = (FieldFogHostState){ 0 };
}

static inline void FieldFogHost_Update(FieldFogHostState* state, const void* owner, int scene, int room, uint32_t frame,
                                       unsigned ticks, bool paused, bool melee, bool charging) {
    if (state->owner != owner || state->scene != scene || state->room != room ||
        (state->valid && frame < state->lastFrame)) {
        FieldFogHost_Reset(state);
        state->owner = owner;
        state->scene = scene;
        state->room = room;
    }
    if (paused || (state->valid && frame == state->lastFrame))
        return;
    const bool pulse = state->valid && melee && (!state->melee || (state->charging && !charging));
    const bool charged = state->charging && !charging;
    state->ticks60 += ticks > 3 ? 3 : ticks;
    state->pulseStrength = pulse ? (charged ? 255 : 105) : 0;
    state->pulseTick = state->ticks60 / 3;
    state->valid = true;
    state->lastFrame = frame;
    state->melee = melee;
    state->charging = charging;
}

static inline bool FieldFogHost_PointValid(float x, float y, float z) {
    return x >= -32767.f && x <= 32767.f && y >= -32767.f && y <= 32767.f && z >= -32767.f && z <= 32767.f;
}

static inline uint8_t FieldFogHost_Density(int percent) {
    return (uint8_t)((percent < 0 ? 0 : percent > 100 ? 100 : percent) * 255 / 100);
}

// Native OoT and MM clocks both count from midnight in unsigned 16-bit turns.
// Smoothstep in fixed Q8 preserves the same fog profile at every rendering rate.
static inline unsigned FieldFogHost_Smoothstep(unsigned progress) {
    return (progress * progress * (768u - 2u * progress) + 32768u) >> 16;
}

static inline uint8_t FieldFogHost_DensityAtTime(int percent, uint16_t clock, bool cavern) {
    const unsigned amount = FieldFogHost_Density(percent);
    if (!amount || cavern)
        return (uint8_t)amount;
    const unsigned dawnEnd = 7u * 65536u / 24u;
    const unsigned dayStart = 11u * 65536u / 24u;
    const unsigned dayEnd = 17u * 65536u / 24u;
    const unsigned nightStart = 20u * 65536u / 24u;
    const unsigned low = 46u; // 18% of night density, a trace of haze in daylight.
    unsigned scale = 256u;
    if (clock >= dawnEnd && clock < dayStart) {
        const unsigned progress = ((unsigned)clock - dawnEnd) * 256u / (dayStart - dawnEnd);
        scale -= (256u - low) * FieldFogHost_Smoothstep(progress) / 256u;
    } else if (clock >= dayStart && clock < dayEnd) {
        scale = low;
    } else if (clock >= dayEnd && clock < nightStart) {
        const unsigned progress = ((unsigned)clock - dayEnd) * 256u / (nightStart - dayEnd);
        scale = low + (256u - low) * FieldFogHost_Smoothstep(progress) / 256u;
    }
    const unsigned scaled = (amount * scale + 128u) / 256u;
    return (uint8_t)(scaled ? scaled : 1u);
}
