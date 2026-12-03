#pragma once

#include "PickupSfx.h"
#include "ComboResolve.h"
#include "rando/CrossForeign.h"

// The reward's home game interprets its item ID. The finder owns playback.
static inline bool PickupSfx_TryPlayForeign(const ComboRando::ForeignItem& item, bool overhead = false) {
    if (item.trap) {
        return false;
    }

    using GetCue = int (*)(const char*);
    const bool rewardIsMm = item.itemGame == ComboRando::GAME_MM;
    const auto getCue = reinterpret_cast<GetCue>(rewardIsMm ? Combo_ResolveSym("2ship", "MM_GetPickupSfxCue")
                                                            : Combo_ResolveSym("soh", "SOH_GetPickupSfxCue"));
    if (!getCue) {
        return false;
    }

    int cue = getCue(item.itemName.c_str());
    if (cue == PICKUP_SFX_COUNT && overhead) {
        cue = PICKUP_SFX_AMMO;
    }
    return cue >= 0 && cue < PICKUP_SFX_COUNT && PickupSfx_TryPlay(static_cast<PickupSfxCue>(cue));
}
