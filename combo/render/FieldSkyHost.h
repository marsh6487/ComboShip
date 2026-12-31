#pragma once
#include <stdint.h>

#define FIELD_SKY_DRAW 57u
#define FIELD_SKY_COLOR 58u
#define FIELD_SKY_CVAR "gEnhancements.Graphics.DynamicSky"

static inline unsigned FieldSkyHost_Flags(unsigned rain, unsigned season, unsigned mm, unsigned strike) {
    return (rain > 255 ? 255 : rain) | ((season <= 3u ? season : 0u) << 8) | ((mm & 1u) << 10) |
           ((strike > 31 ? 31 : strike) << 11);
}
