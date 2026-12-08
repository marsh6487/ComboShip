#ifndef COMBO_BANJO_MASK_GI_H
#define COMBO_BANJO_MASK_GI_H

#include <libultraship/bridge/consolevariablebridge.h>
#include "../gameplay/banjo/BanjoMask.h"
#include "ComboMaskShimmer.h"

static inline void ComboDrawBanjoMaskGi(PlayState* play) {
    if (!BanjoMask_DrawGetItem(play)) {
        GetItem_Draw(play, GID_MASK_KEATON);
        return;
    }
    if (CVarGetInteger("gEnhancements.SkijerNEI.ItemEffects", 0)) {
        const uint8_t amber[4] = { 255, 202, 88, 255 };
        ComboDrawMaskShimmer(play, nullptr, amber, nullptr);
    }
}

#endif
