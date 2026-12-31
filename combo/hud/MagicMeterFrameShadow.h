#ifndef COMBO_HUD_MAGIC_METER_FRAME_SHADOW_H
#define COMBO_HUD_MAGIC_METER_FRAME_SHADOW_H

#include <stdbool.h>
#include <stdint.h>

// Match the existing 2Ship IA8 meter frame shadow. Texture alpha shapes the
// silhouette (including alternate slim-meter artwork), not a filled rectangle.
enum {
    MAGIC_METER_FRAME_SHADOW_OFFSET = 2,
    MAGIC_METER_FRAME_SHADOW_MAX_ALPHA = 100,
};

static inline void MagicMeterFrameShadow_DrawPiece(Gfx** display, const void* texture, int textureWidth,
                                                   int textureHeight, int x, int y, int width, int height,
                                                   bool mirrored, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha) {
    if (alpha == 0 || width <= 0 || height <= 0) {
        return;
    }

    Gfx* dl = *display;
    const int shadowAlpha = alpha > MAGIC_METER_FRAME_SHADOW_MAX_ALPHA ? MAGIC_METER_FRAME_SHADOW_MAX_ALPHA : alpha;
    const int offset = MAGIC_METER_FRAME_SHADOW_OFFSET;
    const int texS = mirrored ? 256 : 0;
    gDPPipeSync(dl++);
    gDPSetPrimColor(dl++, 0, 0, 0, 0, 0, shadowAlpha);
    if (mirrored) {
        gDPLoadTextureBlock(dl++, texture, G_IM_FMT_IA, G_IM_SIZ_8b, textureWidth, textureHeight, 0,
                            G_TX_MIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP, 3, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    } else {
        gDPLoadTextureBlock(dl++, texture, G_IM_FMT_IA, G_IM_SIZ_8b, textureWidth, textureHeight, 0,
                            G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD,
                            G_TX_NOLOD);
    }

    gSPWideTextureRectangle(dl++, (x + offset) * 4, (y + offset) * 4, (x + width + offset) * 4,
                            (y + height + offset) * 4, G_TX_RENDERTILE, texS, 0, 1 << 10, 1 << 10);
    gDPPipeSync(dl++);
    gDPSetPrimColor(dl++, 0, 0, r, g, b, alpha);
    gSPWideTextureRectangle(dl++, x * 4, y * 4, (x + width) * 4, (y + height) * 4, G_TX_RENDERTILE, texS, 0, 1 << 10,
                            1 << 10);
    *display = dl;
}

#endif
