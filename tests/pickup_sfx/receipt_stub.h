#pragma once

#ifdef COMBO_BUILD
#include "../../combo/audio/PickupSfx.h"

#ifdef __cplusplus
extern "C" {
#endif

bool PickupSfx_TryPlay(PickupSfxCue cue) {
    (void)cue;
    return false;
}

PickupSfxCue PickupSfx_ItemCue(int item) {
    (void)item;
    return PICKUP_SFX_COUNT;
}

bool PickupSfx_TryPlayReceivedItem(const PlayState* play, int item, bool allowHighRupee) {
    (void)play;
    (void)item;
    (void)allowHighRupee;
    return false;
}
#if defined(MM_BUILD_DLL)
#ifdef __cplusplus
PickupSfxCheckHeart PickupSfx_BeginCheckHeart(PlayState*, int) {
    return {};
}

void PickupSfx_EndCheckHeart(PickupSfxCheckHeart) {
}

bool PickupSfx_TryPlayCheckReceipt(const PlayState*, int) {
    return false;
}
#else
bool PickupSfx_UsingHeldReceipt(const PlayState* play, const Actor* player) {
    (void)play;
    (void)player;
    return false;
}
#endif
#else
bool PickupSfx_GiveCheckReceipt(PlayState* play, uint8_t item) {
    Item_Give(play, item);
    return false;
}

bool PickupSfx_TryPlayRandomizedItem(int item, int check, bool overhead) {
    (void)item;
    (void)check;
    (void)overhead;
    return false;
}
#endif

#ifdef __cplusplus
}

#ifdef MM_BUILD_DLL
namespace CustomItem {
inline constexpr int CUSTOM_PICKUP_SFX = 1 << 10;
inline constexpr int USE_STOCK_PICKUP_FALLBACK = 1 << 11;
}
#endif
#endif
#endif
