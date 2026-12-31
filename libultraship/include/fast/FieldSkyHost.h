#pragma once
#include <stdint.h>

#define FIELD_SKY_DRAW 57u
#define FIELD_SKY_COLOR 58u
// OoT only: native moon DL follows this marker. Skip only on successful sky composition.
#define FIELD_SKY_NATIVE_MOON 59u
#define FIELD_SKY_CVAR "gEnhancements.Graphics.DynamicSky"
#define FIELD_SKY_CLOUD_STRENGTH "gEnhancements.Graphics.DynamicSky.CloudStrength"
#define FIELD_SKY_STAR_STRENGTH "gEnhancements.Graphics.DynamicSky.StarStrength"

static inline unsigned FieldSkyHost_Flags(unsigned rain, unsigned season, unsigned mm, unsigned strike) {
    return (rain > 255 ? 255 : rain) | ((season <= 3u ? season : 0u) << 8) | ((mm & 1u) << 10) |
           ((strike > 31 ? 31 : strike) << 11);
}

#ifdef __cplusplus
#include <algorithm>
namespace Fast::FieldSky {
// A successful OoT sky pass owns the crescent for this frame only.
// Consume the marker even when the next DL is invalid; never leak into another draw.
struct MoonFallback {
    bool replaced = false;
    void Record(bool mm, bool drawn) {
        replaced = !mm && drawn;
    }
    bool Consume() {
        const bool skip = replaced;
        replaced = false;
        return skip;
    }
};
inline constexpr float Gain(int percent) {
    return float(std::clamp(percent, 0, 100)) / 100.f;
}
} // namespace Fast::FieldSky
#endif
