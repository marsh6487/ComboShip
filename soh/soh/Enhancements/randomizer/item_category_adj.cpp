#include "item_category_adj.h"
#include "z64item.h"
#include "variables.h"
#include "macros.h"
#include "functions.h"

#ifdef COMBO_BUILD
#include "hook_handlers.h"
#endif

bool Randomizer_IsStrayFairyReward(GetItemEntry item) {
    if (item.modIndex != MOD_RANDOMIZER) {
        return false;
    }
    switch (item.getItemId) {
        case RG_MM_STRAY_FAIRY:
        case RG_MM_STRAY_FAIRY_WOODFALL:
        case RG_MM_STRAY_FAIRY_SNOWHEAD:
        case RG_MM_STRAY_FAIRY_GREAT_BAY:
        case RG_MM_STRAY_FAIRY_STONE_TOWER:
            return true;
#ifdef COMBO_BUILD
        case RG_COMBO_FOREIGN: {
            if (item.comboForeignCheck <= RC_UNKNOWN_CHECK || item.comboForeignCheck >= RC_MAX) {
                return false;
            }
            const auto* foreign = OOT_LookupForeignByCheck(static_cast<RandomizerCheck>(item.comboForeignCheck));
            if (foreign == nullptr || foreign->trap || foreign->itemGame != ComboRando::GAME_MM) {
                return false;
            }
            // Older spoilers can omit the category. Match both names emitted by the MM seed loader.
            return foreign->category == "strayFairy" || foreign->itemName.ends_with(" Stray Fairy") ||
                   (foreign->itemName.starts_with("RI_") && foreign->itemName.ends_with("_STRAY_FAIRY"));
        }
#endif
        default:
            return false;
    }
}

GetItemCategory Randomizer_AdjustItemCategory(GetItemEntry item) {
    GetItemCategory category = item.getItemCategory;

    // ComboShip: a foreign check's category already describes the OTHER game's item, so none of the
    // local-inventory downgrades below apply (they'd junk a foreign small key on our skeleton key).
    if (item.modIndex == MOD_RANDOMIZER && item.getItemId == RG_COMBO_FOREIGN) {
        return category;
    }

    // Downgrade bombchus to lesser if the player already has bombchus
    if (INV_CONTENT(ITEM_BOMBCHU) == ITEM_BOMBCHU &&
        ((item.modIndex == MOD_RANDOMIZER && item.getItemId == RG_PROGRESSIVE_BOMBCHU_BAG) ||
         (item.modIndex == MOD_NONE &&
          (item.getItemId == GI_BOMBCHUS_5 || item.getItemId == GI_BOMBCHUS_10 || item.getItemId == GI_BOMBCHUS_20)))) {
        category = ITEM_CATEGORY_LESSER;
    }

    // Downgrade bottles to lesser if the player already has a bottle
    if ((item.modIndex == MOD_RANDOMIZER && item.getItemId >= RG_BOTTLE_WITH_RED_POTION &&
         item.getItemId <= RG_BOTTLE_WITH_POE) ||
        (item.modIndex == MOD_NONE && (item.getItemId == GI_BOTTLE || item.getItemId == GI_MILK_BOTTLE))) {
        if (gSaveContext.inventory.items[SLOT_BOTTLE_1] != ITEM_NONE) {
            category = ITEM_CATEGORY_LESSER;
        }
    }

    // Downgrade keys to junk if the player already has skeleton key
    if (category == ITEM_CATEGORY_SMALL_KEY && Flags_GetRandomizerInf(RAND_INF_HAS_SKELETON_KEY)) {
        category = ITEM_CATEGORY_JUNK;
    }

    return category;
}
