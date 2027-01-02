#ifndef COMBO_RPG_STATS_H
#define COMBO_RPG_STATS_H

#include <stdint.h>

// Stable save order. Pickup ownership stays in OoT's randomizer; MM mirrors the
// result, so a handoff/reload is an idempotent merge rather than another grant.
typedef enum ComboRpgStat {
    COMBO_RPG_DEFENSE,
    COMBO_RPG_SPEED,
    COMBO_RPG_POWER,
    COMBO_RPG_MAGIC,
    COMBO_RPG_CRAWL,
    COMBO_RPG_CLIMB,
    COMBO_RPG_PUSH,
    COMBO_RPG_COUNT
} ComboRpgStat;

typedef struct ComboRpgState {
    uint8_t knownMask;
    uint8_t enabledMask;
    uint8_t level[COMBO_RPG_COUNT];
    uint8_t required[COMBO_RPG_COUNT]; // 0: metadata has not arrived yet
    uint8_t magicTotal;                // Earnable RPG units; 0 is legacy default of 96
    uint8_t quarterHeartsEnabled;
    uint8_t nativeMagicLevel; // actual native magic pickups, independent of RPG-derived ownership flags
} ComboRpgState;

static inline uint8_t ComboRpgState_Required(const ComboRpgState* state, int stat) {
    return state->required[stat] ? state->required[stat] : (stat == COMBO_RPG_MAGIC ? 8 : 5);
}

static inline int ComboRpgState_Enabled(const ComboRpgState* state, int stat) {
    return (state->knownMask & state->enabledMask & (1 << stat)) != 0;
}

static inline float ComboRpgState_Fraction(const ComboRpgState* state, int stat) {
    uint8_t required = ComboRpgState_Required(state, stat);
    uint8_t level = state->level[stat];
    if (!ComboRpgState_Enabled(state, stat))
        return 0.0f;
    return (float)(level < required ? level : required) / required;
}

static inline float ComboRpgState_SpeedMultiplier(const ComboRpgState* state) {
    return 1.0f + 0.4f * ComboRpgState_Fraction(state, COMBO_RPG_SPEED);
}

static inline float ComboRpgState_CrawlMultiplier(const ComboRpgState* state) {
    return 1.0f + 4.0f * ComboRpgState_Fraction(state, COMBO_RPG_CRAWL);
}

static inline float ComboRpgState_MovementBonus(const ComboRpgState* state, int stat) {
    return 5.0f * ComboRpgState_Fraction(state, stat);
}

static inline int16_t ComboRpgState_Defense(const ComboRpgState* state, int16_t healthChange) {
    return healthChange < 0 ? (int16_t)(healthChange * (1.0f - 0.5f * ComboRpgState_Fraction(state, COMBO_RPG_DEFENSE)))
                            : healthChange;
}

static inline uint8_t ComboRpgState_Power(const ComboRpgState* state, uint8_t damage, float roll) {
    float chance = ComboRpgState_Fraction(state, COMBO_RPG_POWER);
    if (chance <= 0.0f || roll > chance)
        return damage;
    return damage > 127 ? 255 : (uint8_t)(damage * 2);
}

static inline uint8_t ComboRpgMagic_NormalizeStatTotal(uint8_t total) {
    return total ? total : 96;
}

static inline int16_t ComboRpgMagic_ComposeCapacity(uint8_t level, uint8_t required, uint8_t total,
                                                    uint8_t nativeTier) {
    const int requiredLevels = required ? required : 1;
    const int earnedLevels = level < requiredLevels ? level : requiredLevels;
    const int statTotal = ComboRpgMagic_NormalizeStatTotal(total);
    const int statCapacity = (2 * earnedLevels * statTotal + requiredLevels) / (2 * requiredLevels);
    const int nativeCapacity = (nativeTier > 2 ? 2 : nativeTier) * 48;
    // Saved current magic is u8 in both hosts. Unexpected extra native tiers
    // must never wrap a high-capacity meter on save, fill or game handoff.
    const int combined = nativeCapacity + statCapacity;
    return combined > UINT8_MAX ? UINT8_MAX : combined;
}

static inline int16_t ComboRpgState_MagicCapacity(const ComboRpgState* state, int16_t nativeCapacity) {
    if (!ComboRpgState_Enabled(state, COMBO_RPG_MAGIC) ||
        (state->level[COMBO_RPG_MAGIC] == 0 && state->nativeMagicLevel == 0))
        return nativeCapacity;
    return ComboRpgMagic_ComposeCapacity(state->level[COMBO_RPG_MAGIC], ComboRpgState_Required(state, COMBO_RPG_MAGIC),
                                         state->magicTotal, state->nativeMagicLevel);
}

static inline int16_t ComboRpgState_HeartCount(const ComboRpgState* state, int16_t capacity) {
    return (capacity + (state->quarterHeartsEnabled ? 15 : 0)) / 16;
}

#endif
