// Include once after the native HUD and texture helpers have been declared.
#pragma once

enum {
    DUNGEON_KEY_STRIP_WIDTH = 56,
    DUNGEON_KEY_STRIP_ICON_OFFSET = 12,
    DUNGEON_KEY_STRIP_DEFAULT_TOP = 137,
};

static inline s16 DungeonKeyHud_DefaultIconX(s16 leftEdge, s16 rightEdge, bool right) {
    return (right ? rightEdge - DUNGEON_KEY_STRIP_WIDTH : leftEdge) + DUNGEON_KEY_STRIP_ICON_OFFSET;
}

static Gfx* DungeonKeyHud_DrawStrip(Gfx* gfx, s16 iconX, s16 top, bool right, u8 alpha, u8 count, Color_RGB8 keyColor,
                                    const char* const* digits) {
    enum { width = DUNGEON_KEY_STRIP_WIDTH, height = 16, bevel = 6 };
    if (alpha == 0)
        return gfx;

    const s16 x = iconX - DUNGEON_KEY_STRIP_ICON_OFFSET;
    const s16 tip = right ? x : x + width;

    // Use three bands to bevel the inward end; the other end meets the viewport edge.
    gDPPipeSync(gfx++);
    gDPSetCombineMode(gfx++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetPrimColor(gfx++, 0, 0, 17, 20, 27, alpha * 3 / 4);
    gDPFillWideRectangle(gfx++, x + (right ? bevel : 0), top, x + width - (right ? 0 : bevel), top + height);
    gDPFillWideRectangle(gfx++, right ? tip + 3 : tip - bevel, top + 2, right ? tip + bevel : tip - 3,
                         top + height - 2);
    gDPFillWideRectangle(gfx++, right ? tip : tip - 3, top + 5, right ? tip + 3 : tip, top + height - 5);

    gDPPipeSync(gfx++);
    gDPSetCombineMode(gfx++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetPrimColor(gfx++, 0, 0, keyColor.r, keyColor.g, keyColor.b, alpha);
    gfx = DUNGEON_KEY_DRAW_IA8(gfx, gSmallKeyCounterIconTex, 16, 16, iconX, top, 16, 16, 1 << 10, 1 << 10);

    // Keep the numeral white, including when a dungeon color is selected.
    gDPPipeSync(gfx++);
    gDPSetPrimColor(gfx++, 0, 0, 255, 255, 255, alpha);
    gDPSetCombineLERP(gfx++, 0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0, 0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0);
    s16 digitX = iconX + 16;
    if (count >= 100) {
        gfx = DUNGEON_KEY_DRAW_I8(gfx, (void*)digits[count / 100], 8, 16, digitX, top, 8, 16, 1 << 10, 1 << 10);
        digitX += 8;
    }
    if (count >= 10) {
        gfx = DUNGEON_KEY_DRAW_I8(gfx, (void*)digits[count / 10 % 10], 8, 16, digitX, top, 8, 16, 1 << 10, 1 << 10);
        digitX += 8;
    }
    return DUNGEON_KEY_DRAW_I8(gfx, (void*)digits[count % 10], 8, 16, digitX, top, 8, 16, 1 << 10, 1 << 10);
}
