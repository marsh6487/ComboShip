#pragma once

#ifdef COMBO_BUILD
static bool PickupSfx_TryPlayReceivedItem(const PlayState* play, int item, bool allowHighRupee) {
    (void)play;
    (void)item;
    (void)allowHighRupee;
    return false;
}
#ifdef __cplusplus
namespace CustomItem {
inline constexpr int CUSTOM_PICKUP_SFX = 1 << 10;
}
#endif
#endif
