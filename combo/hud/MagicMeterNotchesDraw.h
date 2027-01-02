#ifndef COMBO_HUD_MAGIC_METER_NOTCHES_DRAW_H
#define COMBO_HUD_MAGIC_METER_NOTCHES_DRAW_H

#include "MagicMeterNotches.h"

// Called inside the native meter after the colored fill and reservation
// preview. Uses the same alpha and coordinate space as that meter, so the
// existing HUD hide, move, scale and fade behavior also applies to the ticks.
static inline void MagicMeterNotches_Draw(Gfx** display, int16_t capacity, int16_t barWidth, int x, int y, int height,
                                          float scale, bool wide, uint8_t alpha, int basicCost, int standardCost,
                                          int heavyCost) {
    if (alpha == 0 || height <= 0 || !(scale > 0.0f && scale <= 4.0f)) {
        return;
    }
    const int width = (int)(barWidth * scale);
    const int step = MagicMeterNotches_Step(capacity, width, basicCost, standardCost, heavyCost);
    if (step <= 0 || step >= capacity) {
        return;
    }
    Gfx* dl = *display;
    gDPPipeSync(dl++);
    gDPSetCombineMode(dl++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);

    // Two passes: a dark cut that remains readable over the fill/preview, and
    // a narrow pale lip that remains readable over an empty meter.
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 0) {
            gDPSetPrimColor(dl++, 0, 0, 12, 23, 20, alpha * 3 / 4);
        } else {
            gDPSetPrimColor(dl++, 0, 0, 218, 235, 224, alpha * 3 / 4);
        }
        int previousX = 0;
        for (int amount = step; amount < capacity; amount += step) {
            const int offset = MagicMeterNotches_Offset(capacity, barWidth, scale, amount);
            if (offset - previousX < 2 || width - offset < 1) {
                continue;
            }
            previousX = offset;
            const int tickHeight =
                pass == 0 ? MagicMeterNotches_Height(height, MagicMeterNotches_Kind(amount, standardCost, heavyCost))
                          : 1;
            if (wide) {
                gDPFillWideRectangle(dl++, x + offset, y, x + offset + 1, y + tickHeight);
            } else {
                gDPFillRectangle(dl++, x + offset, y, x + offset + 1, y + tickHeight);
            }
        }
    }
    gDPPipeSync(dl++);
    // Restore the meter's fill combiner for the remainder of the native HUD.
    gDPSetCombineLERP(dl++, PRIMITIVE, ENVIRONMENT, TEXEL0, ENVIRONMENT, 0, 0, 0, PRIMITIVE, PRIMITIVE, ENVIRONMENT,
                      TEXEL0, ENVIRONMENT, 0, 0, 0, PRIMITIVE);
    *display = dl;
}

#endif
