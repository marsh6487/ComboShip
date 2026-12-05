#ifndef COMBO_HUD_MAGIC_METER_GEOMETRY_H
#define COMBO_HUD_MAGIC_METER_GEOMETRY_H

#include <stdint.h>

static inline int16_t MagicMeter_BarWidth(int16_t capacity) {
    // Keep the existing 100-unit bar at its original size. Extra capacity
    // grows at half scale, leaving space for the 4:3 A-button prompt.
    if (capacity <= 0) {
        return 0;
    }
    const int width = capacity <= 100 ? capacity : 100 + (capacity - 99) / 2;
    return width <= 148 ? width : 148;
}

static inline int16_t MagicMeter_FillWidth(int16_t capacity, int16_t barWidth, int32_t amount) {
    if (capacity <= 0 || amount <= 0) {
        return 0;
    }
    if (amount >= capacity) {
        return barWidth;
    }
    return (amount * barWidth + capacity / 2) / capacity;
}

#endif
