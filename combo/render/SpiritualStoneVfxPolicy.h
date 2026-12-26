#ifndef COMBO_SPIRITUAL_STONE_VFX_POLICY_H
#define COMBO_SPIRITUAL_STONE_VFX_POLICY_H

#include <stdint.h>

enum {
    STONE_VFX_EMERALD = 1u << 0,
    STONE_VFX_RUBY = 1u << 1,
    STONE_VFX_SAPPHIRE = 1u << 2,
    STONE_VFX_ALL = 7,
};

/* This is presentation only. The caller supplies the actual gameplay accessors,
 * not the raw quest-page toggle. No state from another form/save is inherited. */
static inline unsigned StoneVfx_EnabledMask(int graphics, int emerald, int ruby, int sapphire) {
    return graphics
               ? ((emerald ? STONE_VFX_EMERALD : 0) | (ruby ? STONE_VFX_RUBY : 0) | (sapphire ? STONE_VFX_SAPPHIRE : 0))
               : 0;
}

static inline unsigned StoneVfx_VisibleMask(unsigned enabled, int localBody, int hidden, unsigned opacity) {
    return localBody && !hidden && opacity >= 32 ? enabled & STONE_VFX_ALL : 0;
}

static inline unsigned StoneVfx_ActivityMask(unsigned enabled, unsigned recorded, int currentFrame) {
    return currentFrame ? enabled & recorded & STONE_VFX_ALL : 0;
}

static inline int StoneVfx_Caustics(unsigned visible, unsigned activity) {
    return (visible & activity & STONE_VFX_SAPPHIRE) != 0;
}

static inline int StoneVfx_HasRoom(uintptr_t head, uintptr_t tail, uintptr_t bytes) {
    return tail >= head && tail - head >= bytes;
}

static inline int StoneVfx_Live(unsigned now, unsigned born, unsigned life) {
    return life != 0 && now - born < life;
}
#endif
