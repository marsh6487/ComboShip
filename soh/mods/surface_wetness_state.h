#ifndef SOH_SURFACE_WETNESS_STATE_H
#define SOH_SURFACE_WETNESS_STATE_H
#include <stdint.h>
#include <stdbool.h>

// Cosmetic 20Hz accumulator. State belongs to one live scene, not the save.
// Fixed point, replay-safe, no dependence on drawing or interpolation rate.
typedef struct {
    uint32_t lastFrame, tick, film;
    uint8_t rain;
    bool initialized;
} OotSurfaceWetnessState;

static inline void OotSurfaceWetness_Reset(OotSurfaceWetnessState* state) {
    *state = (OotSurfaceWetnessState){ 0 };
}
static inline void OotSurfaceWetness_Update(OotSurfaceWetnessState* state, uint32_t frame, bool enabled, bool paused,
                                            uint8_t rain) {
    if (!enabled) {
        OotSurfaceWetness_Reset(state);
        return;
    }
    if (state->initialized && state->lastFrame == frame)
        return;
    state->initialized = true;
    state->lastFrame = frame;
    if (paused)
        return;
    ++state->tick;
    state->rain = rain;
    if (rain > 4) {
        // Match the MM candidate: sustained heavy rain reaches full film in
        // roughly 4–5 seconds; drizzle accumulates more slowly.
        const uint32_t next = state->film + 147u + (uint32_t)rain * 589u / 255u;
        state->film = next > 65535u ? 65535u : next;
    } else {
        // A saturated tile film takes about 36 seconds to fully dry.
        state->film = state->film > 92u ? state->film - 92u : 0u;
    }
}
static inline uint16_t OotSurfaceWetness_Packet(const OotSurfaceWetnessState* state) {
    return (uint16_t)(((uint32_t)state->rain << 8) | (state->film >> 8));
}
#endif
