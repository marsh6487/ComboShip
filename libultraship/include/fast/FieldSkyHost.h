#pragma once
#include <stdint.h>

#define FIELD_SKY_DRAW 57u
#define FIELD_SKY_COLOR 58u
// OoT only: native moon DL follows this marker. Skip only on successful sky composition.
#define FIELD_SKY_NATIVE_MOON 59u
#define FIELD_SKY_NATIVE_FILTER 60u
#define FIELD_SKY_NATIVE_STARS 61u
#define FIELD_SKY_CVAR "gEnhancements.Graphics.DynamicSky"
#define FIELD_SKY_CLOUD_STRENGTH "gEnhancements.Graphics.DynamicSky.CloudStrength"
#define FIELD_SKY_STAR_STRENGTH "gEnhancements.Graphics.DynamicSky.StarStrength"

static inline unsigned FieldSkyHost_Flags(unsigned rain, unsigned season, unsigned mm, unsigned strike) {
    return (rain > 255 ? 255 : rain) | ((season <= 3u ? season : 0u) << 8) | ((mm & 1u) << 10) |
           ((strike > 31 ? 31 : strike) << 11);
}

// Rain density alone misses the native overcast transition and seasonal weather.
static inline unsigned FieldSkyHost_Weather(unsigned density, unsigned fullDensity, unsigned overcast) {
    const unsigned rain = fullDensity == 0u ? 0u : density >= fullDensity ? 255u : density * 255u / fullDensity;
    overcast = overcast > 255u ? 255u : overcast;
    return rain > overcast ? rain : overcast;
}

// OoT uses the blend for time of day except during a weather-row transition.
static inline unsigned FieldSkyHost_OotOvercast(unsigned current, unsigned next, unsigned state, unsigned blend) {
    const unsigned from = current == 1u ? 255u : 0u;
    if (state < 3u || (current == 1u) == (next == 1u))
        return from;
    blend = blend > 255u ? 255u : blend;
    return next == 1u ? blend : 255u - blend;
}

#ifdef __cplusplus
#include <algorithm>
namespace Fast::FieldSky {
// A successful OoT sky pass owns the crescent for this frame only.
// Consume the marker even when the next DL is invalid; never leak into another draw.
struct MoonFallback {
    bool replaced = false, filter = false, stars = false;
    void Record(bool mm, bool drawn, bool cloudsEnabled = true, bool starsEnabled = true) {
        replaced = !mm && drawn;
        filter = drawn && cloudsEnabled;
        stars = mm && drawn && starsEnabled;
    }
    bool ConsumeFilter() {
        const bool skip = filter;
        filter = false;
        return skip;
    }
    bool ConsumeStars() {
        const bool skip = stars;
        stars = false;
        return skip;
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
