#pragma once

#include "NotificationBannerState.h"
#include "../menu/ComboCollectibleShimmer.h"
#include <string_view>

namespace ComboNotification {
// A receipt describes the granted pickup. Refill and currency IDs are not
// inventory slots, and both games use the same grayscale art for every rupee.
inline Icon CollectibleIcon(int owner, ComboCollectibleShimmerProfile profile) {
    const auto* palette = ComboCollectibleShimmer_Palette(owner, profile);
    Icon result{ owner ? "__OTR__parameter_static/" : "__OTR__textures/parameter_static/", owner };
    result.path += profile == CW_COLLECTIBLE_HEART ? "gHeartFullTex" : "gRupeeCounterIconTex";
    for (int i = 0; i < 3; ++i)
        result.tint[i] = palette->rgb[i] / 255.f;
    return result;
}

inline Icon InventoryIcon(int owner, const char* texture) {
    Icon result{ owner ? "__OTR__icon_item_static_yar/" : "__OTR__textures/icon_item_static/", owner };
    result.path += texture;
    return result;
}

inline Icon HeartIcon(int owner, bool piece) {
    Icon result{ owner ? "__OTR__icon_item_24_static_yar/" : "__OTR__textures/icon_item_24_static/", owner };
    result.path += !piece  ? "gQuestIconHeartContainerTex"
                   : owner ? "gQuestIconPieceOfHeartTex"
                           : "gQuestIconHeartPieceTex";
    return result;
}

// Match canonical catalog keys, never localized banner text, bank attribution,
// or substrings such as "Bomb Bag", "Fire Arrows" or "Deku Nut Bag".
inline Icon PickupIcon(int owner, std::string_view key) {
    if (key.starts_with("Buy "))
        key.remove_prefix(4);
    if (key == "Green Rupee" || key == "Greg the Green Rupee" || key == "Green Rupee (LOSER)")
        return CollectibleIcon(owner, CW_COLLECTIBLE_GREEN);
    if (key == "Blue Rupee")
        return CollectibleIcon(owner, CW_COLLECTIBLE_BLUE);
    if (key == "Yellow Rupee" || key == "10 Rupees")
        return CollectibleIcon(owner, CW_COLLECTIBLE_YELLOW);
    if (key == "Red Rupee")
        return CollectibleIcon(owner, CW_COLLECTIBLE_RED);
    if (key == "Purple Rupee")
        return CollectibleIcon(owner, CW_COLLECTIBLE_PURPLE);
    if (key == "Silver Rupee" ||
        (!owner && (key.ends_with(" Silver") || key.find(" Silver: ") != std::string_view::npos)))
        return CollectibleIcon(owner, CW_COLLECTIBLE_SILVER);
    if (key == "Huge Rupee" || key == "Gold Rupee" || key == "Orange Rupee")
        return CollectibleIcon(owner, CW_COLLECTIBLE_LARGE);
    if (key == "Recovery Heart" || key == "Heart")
        return CollectibleIcon(owner, CW_COLLECTIBLE_HEART);
    if (key == "Heart Container")
        return HeartIcon(owner, false);
    if (key == "Heart Piece" || key == "Piece of Heart" || key == "Piece of Heart (WINNER)" || key == "Quarter Heart")
        return HeartIcon(owner, true);
    // OoT puts the count last, MM puts it first. Strip only numeric counts.
    if (key == "Bombs (5) [25]" || key == "Bombs (5) [35]")
        key = "Bombs";
    const auto numeric = [](std::string_view n) {
        return !n.empty() && n.find_first_not_of("0123456789") == std::string_view::npos;
    };
    const auto first = key.find(' ');
    const auto last = key.rfind(" (");
    if (first != std::string_view::npos && numeric(key.substr(0, first)))
        key.remove_prefix(first + 1);
    else if (last != std::string_view::npos && key.ends_with(')') &&
             numeric(key.substr(last + 2, key.size() - last - 3)))
        key = key.substr(0, last);
    // MM slingshot ammunition is stored in the OoT archive too.
    if (key == "Deku Seeds")
        return InventoryIcon(0, "gItemIconDekuSeedsTex");
    if (key == "Bombs" || key == "Bomb")
        return InventoryIcon(owner, "gItemIconBombTex");
    if (key == "Bombchus" || key == "Bombchu")
        return InventoryIcon(owner, "gItemIconBombchuTex");
    if (key == "Deku Nuts" || key == "Deku Nut")
        return InventoryIcon(owner, "gItemIconDekuNutTex");
    if (key == "Deku Sticks" || key == "Deku Stick")
        return InventoryIcon(owner, "gItemIconDekuStickTex");
    if (key == "Arrows")
        return InventoryIcon(owner, "gItemIconBowTex");
    if (!owner && key == "Milk")
        return InventoryIcon(owner, "gItemIconBottleMilkFullTex");
    return {};
}
} // namespace ComboNotification
