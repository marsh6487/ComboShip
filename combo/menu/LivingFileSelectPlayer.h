#pragma once

/* Title-screen-only preview state. No player actor or save context is needed.
 * Include after the host's global.h for GraphicsContext. */
#include <stdbool.h>
#include <stdint.h>

enum { LIVING_FILE_SELECT_IDLE_FRAMES = 89 };
typedef struct LivingFileSelectPlayerState {
    uint16_t frame;
    int16_t yaw;
} LivingFileSelectPlayerState;

/* Call once per menu update, with the raw horizontal right-stick axis. */
static inline void LivingFileSelectPlayer_Update(LivingFileSelectPlayerState* state, int stickX) {
    if (!state)
        return;
    if (stickX > 127)
        stickX = 127;
    if (stickX < -127)
        stickX = -127;
    const int deadzone = 18;
    int magnitude = stickX < 0 ? -stickX : stickX;
    if (magnitude > deadzone) {
        const int rotation = (magnitude - deadzone) * 1000 / (127 - deadzone);
        state->yaw = (int16_t)((uint16_t)state->yaw + (stickX < 0 ? -rotation : rotation));
    }
    state->frame = (state->frame + 1) % LIVING_FILE_SELECT_IDLE_FRAMES;
}

#ifdef __cplusplus
extern "C" {
#endif
/* Current native model-view must already place the preview at its ground plane.
 * Din is approximately 6800 native units tall. The renderer applies yaw itself.
 * Returns false without drawing if the mounted native resources cannot be used.
 * Season indices: 0 spring, 1 summer, 2 autumn, 3 winter.
 * Caller sets lighting/view/opaque setup and restores normal menu segments. */
bool LivingFileSelectPlayer_Draw(GraphicsContext* gfxCtx, int season, const LivingFileSelectPlayerState* state);
#ifdef __cplusplus
}
#endif
