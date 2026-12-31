#pragma once

#include "fast/FieldSurfaceMaterial.h"
#include <array>
#include <algorithm>

namespace Fast::FieldEnvironment {
inline constexpr std::array<const char*, 15> StrengthKeys = {
    FIELD_ENV_CVAR("Lamps.Strength"),    FIELD_ENV_CVAR("Occlusion.Strength"),  FIELD_ENV_CVAR("Caustics.Strength"),
    FIELD_ENV_CVAR("Shafts.Strength"),   FIELD_ENV_CVAR("Canopy.Strength"),     FIELD_ENV_CVAR("Motes.Strength"),
    FIELD_ENV_CVAR("Distance.Strength"), FIELD_ENV_CVAR("Heat.Strength"),       FIELD_ENV_CVAR("Clouds.Strength"),
    FIELD_ENV_CVAR("Seasons.Strength"),  FIELD_ENV_CVAR("FireArrows.Strength"), FIELD_ENV_CVAR("Magic.Strength"),
    FIELD_ENV_CVAR("Fairies.Strength"),  FIELD_ENV_CVAR("Forms.Strength"),      FIELD_ENV_CVAR("Storm.Strength"),
};
inline constexpr float Gain(int percent) {
    return float(std::clamp(percent, 0, 100)) / 100.f;
}
} // namespace Fast::FieldEnvironment
