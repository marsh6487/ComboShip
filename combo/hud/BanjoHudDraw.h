#ifndef COMBO_BANJO_HUD_DRAW_H
#define COMBO_BANJO_HUD_DRAW_H

#include "combo/gameplay/banjo/BanjoMask.h"
#include "align_asset_macro.h"
#include <stdint.h>

#include "BanjoHudLabelData.inc"

static inline const uint8_t* BanjoHud_LabelTexture(BanjoHudLabel label) {
    static const uint8_t* const textures[BANJO_HUD_LABEL_COUNT] = {
        [BANJO_HUD_JUMP] = sBanjoHudJump,         [BANJO_HUD_FLAP] = sBanjoHudFlap,
        [BANJO_HUD_GLIDE] = sBanjoHudGlide,       [BANJO_HUD_FLY] = sBanjoHudFly,
        [BANJO_HUD_CLIMB] = sBanjoHudClimb,       [BANJO_HUD_ROLL] = sBanjoHudRoll,
        [BANJO_HUD_DART] = sBanjoHudDart,         [BANJO_HUD_TOSS_EGG] = sBanjoHudTossEgg,
        [BANJO_HUD_BACKFLIP] = sBanjoHudBackflip,
    };
    return textures[label];
}

static inline bool BanjoHud_UsesCustomA(BanjoHudActions hud, uint16_t nativeAction) {
    // Keep the host's localized interaction labels, including Talk and Open.
    return hud.active && (nativeAction == DO_ACTION_NONE || nativeAction == DO_ACTION_ATTACK ||
                          nativeAction == DO_ACTION_JUMP || nativeAction == DO_ACTION_PUTAWAY);
}

static inline void BanjoHud_DrawForwardEggHint(Gfx** display, int bLeft, int bTop, int bWidth, uint8_t alpha) {
    enum { WIDTH = 112, HEIGHT = 16 };
    const int minX = OTRGetRectDimensionFromLeftEdge(4);
    const int maxX = OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH - 4) - WIDTH;
    const int left = CLAMP(bLeft + (bWidth - WIDTH) / 2, minX, maxX);
    const int hintTop = bTop + 48 + HEIGHT <= SCREEN_HEIGHT - 4 ? bTop + 48 : bTop - HEIGHT - 4;
    const int top = CLAMP(hintTop, 4, SCREEN_HEIGHT - 4 - HEIGHT);
    Gfx* dl = *display;

    gDPPipeSync(dl++);
    gDPSetCombineMode(dl++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetPrimColor(dl++, 0, 0, 255, 255, 255, alpha);
    gDPLoadTextureBlock_4b(dl++, sBanjoHudForwardEgg, G_IM_FMT_IA, WIDTH, HEIGHT, 0, G_TX_NOMIRROR | G_TX_CLAMP,
                           G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    gSPWideTextureRectangle(dl++, left * 4, top * 4, (left + WIDTH) * 4, (top + HEIGHT) * 4, G_TX_RENDERTILE, 0, 0,
                            1024, 1024);
    *display = dl;
}

#endif
