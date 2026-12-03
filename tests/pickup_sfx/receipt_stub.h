#pragma once

#include <stdint.h>

#ifdef COMBO_BUILD
static inline bool PickupSfx_TryPlayReceivedItem(const PlayState* play, int item, bool allowHighRupee) {
    (void)play;
    (void)item;
    (void)allowHighRupee;
    return false;
}
#if defined(MM_BUILD_DLL) || defined(PICKUP_SFX_MM_FIXTURE)
#ifdef __cplusplus
enum { PICKUP_SFX_AMMO };

struct PickupSfxCheckHeart {
    bool played = false;
};

static inline PickupSfxCheckHeart PickupSfx_BeginCheckHeart(PlayState*, int) {
    return {};
}

static inline void PickupSfx_EndCheckHeart(PickupSfxCheckHeart) {
}

static inline bool PickupSfx_TryPlayCheckReceipt(const PlayState*, int) {
    return false;
}

static inline bool PickupSfx_TryPlay(int) {
    return false;
}

namespace CustomItem {
inline constexpr int CUSTOM_PICKUP_SFX = 1 << 10;
}
#else
static inline bool PickupSfx_UsingHeldReceipt(const PlayState* play, const Actor* player) {
    (void)play;
    (void)player;
    return false;
}
#endif
#else
static inline bool PickupSfx_GiveCheckReceipt(PlayState* play, uint8_t item) {
    Item_Give(play, item);
    return false;
}
#endif
#endif
