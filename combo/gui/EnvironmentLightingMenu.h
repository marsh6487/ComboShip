#pragma once

#include <fast/FieldSurfaceMaterial.h>
#include <fast/FieldEnvironmentStrength.h>

namespace EnvironmentLightingMenu {
inline constexpr char Enabled[] = FIELD_ENV_CVAR("Enabled");
inline constexpr char Strength[] = FIELD_ENV_CVAR("Strength");
inline constexpr char FogHeight[] = FIELD_ENV_CVAR("FogHeight");
inline constexpr char FogHeightTooltip[] = "Lower outdoor mist toward the ground. 100% restores the original height. "
                                           "Mist in OoT's Ice Cavern stays unchanged.";

struct Effect {
    const char* cvar;
    const char* label;
    const char* tooltip;
};

// Use the same keys and labels in both games so ComboShip search groups duplicate settings.
inline constexpr Effect Effects[] = {
    { FIELD_ENV_CVAR("Lamps"), "Wider Lamp Coverage",
      "Spread the glow of nearby lamps across indoor and outdoor surfaces." },
    { FIELD_ENV_CVAR("Occlusion"), "Ambient Occlusion", "Add soft shadows where surfaces meet." },
    { FIELD_ENV_CVAR("Caustics"), "Projected Water Caustics",
      "Cast moving ripples of light onto pool beds and banks." },
    { FIELD_ENV_CVAR("Shafts"), "Sun Shafts", "Show beams of sunlight in wooded areas." },
    { FIELD_ENV_CVAR("Canopy"), "Canopy Shadows", "Cast dappled shade through fixed canopy openings." },
    { FIELD_ENV_CVAR("Motes"), "Drifting Motes", "Show drifting pollen by day and pulsing fireflies at night." },
    { FIELD_ENV_CVAR("Distance"), "Atmospheric Perspective", "Soften the contrast of distant terrain." },
    { FIELD_ENV_CVAR("Heat"), "Heat Shimmer", "Let distant scenery shimmer in the summer heat." },
    { FIELD_ENV_CVAR("Clouds"), "Cloud Shadows", "Move broad patches of shade over the landscape." },
    { FIELD_ENV_CVAR("Seasons"), "Seasonal Lighting", "Change the color of outdoor light with the season." },
    { FIELD_ENV_CVAR("FireArrows"), "Fire Arrow and Seed Lighting",
      "Cast warm light from fire arrows and fire seeds as they fly." },
    { FIELD_ENV_CVAR("Magic"), "Magical Projectile Lighting",
      "Cast colored light from ice and light arrows, SW97 projectiles and other spells." },
    { FIELD_ENV_CVAR("Fairies"), "Fairy Lighting", "Let moving fairies illuminate nearby surfaces." },
    { FIELD_ENV_CVAR("Forms"), "Medallion Form Lighting",
      "Let your active medallion form cast its own colored light." },
    { FIELD_ENV_CVAR("Storm"), "Storm Lighting",
      "Let the game's lightning flashes illuminate mist, cast directional shadows and reflect on wet surfaces." },
};
static_assert(sizeof(Effects) / sizeof(Effects[0]) == Fast::FieldEnvironment::StrengthKeys.size());
} // namespace EnvironmentLightingMenu
