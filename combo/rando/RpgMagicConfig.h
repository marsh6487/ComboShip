#pragma once

#include <stdint.h>

// Seed option indices are stable: zero means the pre-existing automatic amount.
static inline uint8_t ComboRpgMagic_FinalCapacity(uint8_t maxIndex, int adjustable, int includeNative) {
    if (maxIndex == 0)
        return (adjustable ? 100 : 96) + (includeNative ? 48 : 0);
    return maxIndex > 169 ? 240 : 71 + maxIndex;
}

static inline uint8_t ComboRpgMagic_StatTotal(uint8_t maxIndex, int adjustable, int includeNative) {
    return ComboRpgMagic_FinalCapacity(maxIndex, adjustable, includeNative) - (includeNative ? 48 : 0);
}

// With new capacity settings, collecting all available upgrades must reach the
// configured maximum; a required pickup must add at least one whole magic unit.
static inline uint8_t ComboRpgMagic_EffectiveRequired(uint8_t required, uint8_t poolCount, uint8_t statTotal,
                                                      int newSettings) {
    if (!required)
        required = 1;
    if (!newSettings)
        return required;
    if (required > poolCount)
        required = poolCount;
    if (required > statTotal)
        required = statTotal;
    return required ? required : 1;
}
