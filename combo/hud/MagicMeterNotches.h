#ifndef COMBO_HUD_MAGIC_METER_NOTCHES_H
#define COMBO_HUD_MAGIC_METER_NOTCHES_H

#include "MagicMeterGeometry.h"

#define MAGIC_METER_NOTCHES_CVAR "gEnhancements.Graphics.MagicSpellNotches"

// Actual native costs in both hosts' arrow and spell tables. The focused
// regression checks these anchors against the production cost tables
// (including alternative-medallion entry costs) so the HUD cannot drift.
enum {
    MAGIC_METER_COST_BASIC = 4,
    MAGIC_METER_COST_STANDARD = 12,
    MAGIC_METER_COST_HEAVY = 24,
};

enum {
    MAGIC_METER_NOTCH_MIN_SPACING = 3,
    MAGIC_METER_NOTCH_MAX_COUNT = 48,
};

typedef enum {
    MAGIC_METER_NOTCH_BASIC = 0,
    MAGIC_METER_NOTCH_STANDARD,
    MAGIC_METER_NOTCH_HEAVY,
} MagicMeterNotchKind;

// The base steps are magic units, not screen pixels. Omit the finer division
// when a compressed/large RPG meter would make the ticks illegible. The
// fallback is always a whole multiple of the heavy spell cost.
static inline int MagicMeterNotches_Step(int16_t capacity, int width, int basicCost, int standardCost, int heavyCost) {
    if (capacity <= 0 || width < MAGIC_METER_NOTCH_MIN_SPACING || basicCost <= 0 || standardCost <= 0 ||
        heavyCost <= 0) {
        return 0;
    }
    const int limit = width / MAGIC_METER_NOTCH_MIN_SPACING < MAGIC_METER_NOTCH_MAX_COUNT
                          ? width / MAGIC_METER_NOTCH_MIN_SPACING
                          : MAGIC_METER_NOTCH_MAX_COUNT;
    if (basicCost * limit >= capacity) {
        return basicCost;
    }
    if (standardCost * limit >= capacity) {
        return standardCost;
    }
    return heavyCost * ((capacity + heavyCost * limit - 1) / (heavyCost * limit));
}

static inline MagicMeterNotchKind MagicMeterNotches_Kind(int amount, int standardCost, int heavyCost) {
    if (amount % heavyCost == 0) {
        return MAGIC_METER_NOTCH_HEAVY;
    }
    return amount % standardCost == 0 ? MAGIC_METER_NOTCH_STANDARD : MAGIC_METER_NOTCH_BASIC;
}

// Match the order of operations in the native fill geometry, including MM's
// editor scaling (its original integer fill width is rounded before scaling).
static inline int MagicMeterNotches_Offset(int16_t capacity, int16_t barWidth, float scale, int amount) {
    return (int)(MagicMeter_FillWidth(capacity, barWidth, amount) * scale);
}

static inline int MagicMeterNotches_Height(int height, MagicMeterNotchKind kind) {
    if (kind == MAGIC_METER_NOTCH_HEAVY) {
        return height;
    }
    const int result = kind == MAGIC_METER_NOTCH_STANDARD ? (height + 1) / 2 : (height + 3) / 4;
    return result > 0 ? result : 1;
}

#endif
