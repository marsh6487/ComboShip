#pragma once

#include <soh/OTRGlobals.h>
#include "combo/rando/ContainerTint.h"
#include "combo/rando/ContainerTintColors.h"
#include "soh/Enhancements/randomizer/item_category_adj.h"
#include "soh/Enhancements/randomizer/randomizer.h"
#include "macros.h"
#include "variables.h"

namespace Rando::ContainerTint {
inline bool Enabled() {
    return IS_RANDO && CVarGetInteger(CVAR_ENHANCEMENT("ChestSizeAndTextureMatchContents"), 0) &&
           (!CVarGetInteger(CVAR_ENHANCEMENT("ChestSizeDependsStoneOfAgony"), 0) ||
            CHECK_QUEST_ITEM(QUEST_STONE_OF_AGONY));
}

inline u32 ForCheck(RandomizerCheck check) {
    if (check == RC_UNKNOWN_CHECK) {
        return 0;
    }
    auto context = Context::GetInstance();
    const auto* itemLocation = context->GetItemLocation(check);
    if (itemLocation->HasObtained() || itemLocation->GetPlacedRandomizerGet() == RG_NONE) {
        return 0;
    }
    const GetItemEntry item = context->GetFinalGIEntry(check, true, GI_NONE);
    return ComboRando::ContainerTintColors::PackedColor(
        static_cast<ComboRando::ContainerTintColors::Category>(Randomizer_AdjustItemCategory(item)));
}
} // namespace Rando::ContainerTint
