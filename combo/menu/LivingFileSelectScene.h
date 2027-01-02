#pragma once
#include <stdint.h>
#include <string.h>
#include "LivingFileSelectPlayer.h"

// Preview clocks and pose are local to the file chooser. Never advance an
// active save's game time, entrance, weather, seasonal ownership or actor state.
typedef struct {
    LivingFileSelectPlayerState player;
    uint32_t frame;
    uint16_t time;
    int8_t slot;
    uint8_t season;
    uint8_t initialized;
} LivingFileSelectSceneState;

static inline uint8_t LivingFileSelect_Season(unsigned season, unsigned owned) {
    if (season == 4 || (season < 4 && (owned & (1u << season))))
        return (uint8_t)season;
    for (unsigned i = 0; i < 4; ++i) {
        if (owned & (1u << i))
            return (uint8_t)i;
    }
    return 4;
}

static inline int LivingFileSelect_IsDay(uint16_t time) {
    return time >= 0x4000u && time < 0xC000u;
}

static inline void LivingFileSelectScene_Update(LivingFileSelectSceneState* state, uint32_t frame, int slot,
                                                unsigned season, uint16_t time, int stickX, int flow) {
    season = season <= 4 ? season : 4;
    if (!state->initialized || frame < state->frame) {
        memset(state, 0, sizeof(*state));
        state->slot = -2;
        state->initialized = 1;
    }
    if (state->slot != slot || state->season != season) {
        state->slot = slot;
        state->season = season <= 4 ? season : 4;
        state->time = time;
    } else if (flow && state->frame != frame) {
        state->time = (uint16_t)(state->time + 48u);
    }
    if (state->frame != frame)
        LivingFileSelectPlayer_Update(&state->player, stickX);
    state->frame = frame;
}

// The render-only outdoor stages have their own weather cadence. The active
// season influences the preview; this is deliberately not a gameplay forecast.
static inline unsigned LivingFileSelectScene_Storm(const LivingFileSelectSceneState* state) {
    if (state->season == 3)
        return 95; // snow/cloud cover
    if (state->season != 0 && state->season != 2)
        return 0;
    unsigned phase = state->frame % 1200u;
    if (phase < 420 || phase >= 1020)
        return 0;
    unsigned edge = phase < 720 ? phase - 420 : 1020 - phase;
    return edge > 120 ? 190 : edge * 190 / 120;
}
