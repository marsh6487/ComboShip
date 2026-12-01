// Include once after the native HUD and texture helpers have been declared.
#pragma once

enum {
    DUNGEON_KEY_STRIP_WIDTH = 56,
    DUNGEON_KEY_STRIP_ICON_OFFSET = 12,
    DUNGEON_KEY_STRIP_DEFAULT_TOP = 137,
    DUNGEON_KEY_PLACARD_HEIGHT = 14,
    DUNGEON_KEY_PLACARD_MASK_WIDTH = 128,
    DUNGEON_KEY_PLACARD_MASK_HEIGHT = 32,
};

static inline s16 DungeonKeyHud_DefaultIconX(s16 leftEdge, s16 rightEdge, bool right) {
    return (right ? rightEdge - DUNGEON_KEY_STRIP_WIDTH : leftEdge) + DUNGEON_KEY_STRIP_ICON_OFFSET;
}

static const u8* DungeonKeyHud_PlacardMask(bool right) {
    enum { width = DUNGEON_KEY_PLACARD_MASK_WIDTH, height = DUNGEON_KEY_PLACARD_MASK_HEIGHT, fadeWidth = 88 };
    static ALIGN_ASSET(8) u8 masks[2][height][width];
    static bool initialized = false;
    if (!initialized) {
        for (int y = 0; y < height; ++y) {
            const int edge = y < height / 2 ? height / 2 - 1 - y : y - height / 2;
            const int bevel = edge > 3 ? (edge - 3) * 14 : 0;
            for (int x = 0; x < width; ++x) {
                // Subtexel coverage on the chamfer and a smooth fade toward the viewport edge.
                const int coverage = CLAMP((x * 12 + 9 - bevel) * 255 / 12, 0, 255);
                const int tail = CLAMP_MAX(width - 1 - x, fadeWidth);
                const int opacity =
                    255 * tail * tail * (3 * fadeWidth - 2 * tail) / (fadeWidth * fadeWidth * fadeWidth);
                const u8 pixel = coverage * opacity / 255;
                masks[1][y][x] = pixel;
                masks[0][y][width - 1 - x] = pixel;
            }
        }
        initialized = true;
    }
    return masks[right][0];
}

static Gfx* DungeonKeyHud_DrawStrip(Gfx* gfx, s16 iconX, s16 top, bool right, u8 alpha, u8 count, Color_RGB8 keyColor,
                                    const char* const* digits) {
    enum { width = DUNGEON_KEY_STRIP_WIDTH, height = DUNGEON_KEY_PLACARD_HEIGHT };
    if (alpha == 0)
        return gfx;

    const s16 x = iconX - DUNGEON_KEY_STRIP_ICON_OFFSET;
    const s16 placardTop = top + 1;
    const u8* mask = DungeonKeyHud_PlacardMask(right);
    gDPPipeSync(gfx++);
    gDPSetCombineLERP(gfx++, 0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0, 0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0);
    gDPSetPrimColor(gfx++, 0, 0, 26, 24, 22, alpha * 4 / 5);
    gDPLoadTextureBlock(gfx++, mask, G_IM_FMT_I, G_IM_SIZ_8b, DUNGEON_KEY_PLACARD_MASK_WIDTH,
                        DUNGEON_KEY_PLACARD_MASK_HEIGHT, 0, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP,
                        G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    gSPWideTextureRectangle(gfx++, x * 4, placardTop * 4, (x + width) * 4, (placardTop + height) * 4, G_TX_RENDERTILE,
                            0, 0, (DUNGEON_KEY_PLACARD_MASK_WIDTH << 10) / width,
                            (DUNGEON_KEY_PLACARD_MASK_HEIGHT << 10) / height);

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
