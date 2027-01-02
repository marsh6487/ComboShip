#pragma once

#include "NotificationPickupIcons.h"
#include "../../soh/include/z64item.h"

namespace ComboNotification {
// Native freestanding checks may have no English catalog key at all.
inline Icon OotPickupIcon(int item) {
    switch (item) {
        case ITEM_HEART_CONTAINER:
            return HeartIcon(0, false);
        case ITEM_HEART_PIECE:
        case ITEM_HEART_PIECE_2:
            return HeartIcon(0, true);
        case ITEM_HEART:
            return CollectibleIcon(0, CW_COLLECTIBLE_HEART);
        case ITEM_RUPEE_GREEN:
            return CollectibleIcon(0, CW_COLLECTIBLE_GREEN);
        case ITEM_RUPEE_BLUE:
            return CollectibleIcon(0, CW_COLLECTIBLE_BLUE);
        case ITEM_RUPEE_RED:
            return CollectibleIcon(0, CW_COLLECTIBLE_RED);
        case ITEM_RUPEE_PURPLE:
            return CollectibleIcon(0, CW_COLLECTIBLE_PURPLE);
        case ITEM_RUPEE_GOLD:
            return CollectibleIcon(0, CW_COLLECTIBLE_LARGE);
        case ITEM_SEEDS:
        case ITEM_SEEDS_30:
            return InventoryIcon(0, "gItemIconDekuSeedsTex");
        case ITEM_BOMBS_5:
        case ITEM_BOMBS_10:
        case ITEM_BOMBS_20:
        case ITEM_BOMBS_30:
            return InventoryIcon(0, "gItemIconBombTex");
        case ITEM_BOMBCHUS_5:
        case ITEM_BOMBCHUS_20:
            return InventoryIcon(0, "gItemIconBombchuTex");
        case ITEM_STICKS_5:
        case ITEM_STICKS_10:
        case ITEM_STICK_UPGRADE_20:
        case ITEM_STICK_UPGRADE_30:
            return InventoryIcon(0, "gItemIconDekuStickTex");
        case ITEM_NUTS_5:
        case ITEM_NUTS_10:
        case ITEM_NUT_UPGRADE_30:
        case ITEM_NUT_UPGRADE_40:
            return InventoryIcon(0, "gItemIconDekuNutTex");
        case ITEM_ARROWS_SMALL:
        case ITEM_ARROWS_MEDIUM:
        case ITEM_ARROWS_LARGE:
            return InventoryIcon(0, "gItemIconBowTex");
        case ITEM_MILK:
            return InventoryIcon(0, "gItemIconBottleMilkFullTex");
        default:
            return {};
    }
}
} // namespace ComboNotification
