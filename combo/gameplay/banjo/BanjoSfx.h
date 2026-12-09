#ifndef COMBO_BANJO_SFX_H
#define COMBO_BANJO_SFX_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BANJO_SFX_STEP,
    BANJO_SFX_JUMP,
    BANJO_SFX_ROLL,
    BANJO_SFX_TROT_STEP,
    BANJO_SFX_KAZOOIE_OUT,
    BANJO_SFX_FLAP,
    BANJO_SFX_FLAP_EFFORT,
    BANJO_SFX_FLIGHT_LIFTOFF,
    BANJO_SFX_FLIGHT_WING,
    BANJO_SFX_DART,
    BANJO_SFX_POUND_FALL,
    BANJO_SFX_POUND_IMPACT,
    BANJO_SFX_FORWARD_WINDUP,
    BANJO_SFX_FORWARD_EGG,
    BANJO_SFX_REAR_EGG,
    BANJO_SFX_EGG_BOUNCE,
    BANJO_SFX_EGG_BREAK,
    BANJO_SFX_EGG_BLAST,
    BANJO_SFX_EGG_SPLASH,
    BANJO_SFX_FLIP_LAUNCH,
    BANJO_SFX_FLIP_SWIPE,
    BANJO_SFX_COUNT,
} BanjoSfxCue;

// Prepare returns the number of cues ready to play.
// Prepare and Play run on the game thread. Mix and Reset may run on the audio thread.
size_t BanjoSfx_Prepare(void);
void BanjoSfx_Play(BanjoSfxCue cue);
void BanjoSfx_Mix(int16_t* output, size_t frames, float gain);
void BanjoSfx_Reset(void);

#ifdef __cplusplus
}
#endif

#endif
