#pragma once

#include "combo/rando/ContainerCategoryColors.h"
#include <libultraship/bridge/consolevariablebridge.h>

namespace ComboRando::ContainerTintColors {
using ContainerCategoryColors::Category;

// Container Colors palette by Skeijers. Particle cues keep their own palette.
struct Setting {
    const char* label;
    const char* name;
    int32_t color;
};

inline constexpr Setting Settings[] = {
    {},
    { "Lesser Item", "gMods.ContainerColors.Lesser", 0xFA7828 },
    { "Health Upgrade", "gMods.ContainerColors.Health", 0xFA283C },
    { "Boss Key", "gMods.ContainerColors.BossKey", 0x00C8FF },
    { "Small Key", "gMods.ContainerColors.SmallKey", 0xBEBEC8 },
    { "Skulltula Token", "gMods.ContainerColors.Token", 0xFFFABE },
    { "Major Item", "gMods.ContainerColors.Major", 0xFAB928 },
    { "Mask", "gMods.ContainerColors.Mask", 0xB43CDC },
    { "Stray Fairy", "gMods.ContainerColors.StrayFairy", 0xFF82DC },
};

inline uint32_t PackedColor(Category category) {
    const auto index = static_cast<unsigned>(category);
    if (index == 0 || index >= sizeof(Settings) / sizeof(Settings[0])) {
        return 0;
    }
    const auto& setting = Settings[index];
    return 0xFF000000u | (static_cast<uint32_t>(CVarGetInteger(setting.name, setting.color)) & 0xFFFFFFu);
}
} // namespace ComboRando::ContainerTintColors
