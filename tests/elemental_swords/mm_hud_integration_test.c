// The actual icon renderer and HUD editor execute together; only CVar, item and
// screen-edge services are fixtures. The badge must follow the submitted icon.
#define main BadgeUnitMain
#include "hud_badge_test.c"
#undef main
#include "2s2h/BenGui/HudEditor.h"
#include "mods/extended_inventory.h"
#include <libultraship/bridge/consolevariablebridge.h>

HudEditorElementID hudEditorActiveElement = HUD_EDITOR_ELEMENT_NONE;
HudEditorElementMode hudEditorOverrideNextElemMode = HUD_EDITOR_ELEMENT_MODE_NONE;
HudEditorElement hudEditorElements[HUD_EDITOR_ELEMENT_MAX] = {
    [HUD_EDITOR_ELEMENT_B] = HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_B, "B Button", "B", 167, 17, 100, 255, 120, 255, "Buttons.B"),
    [HUD_EDITOR_ELEMENT_C_LEFT] = HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_C_LEFT, "C-Left Button", "CLeft", 227, 18, 255, 240, 0, 255, "Buttons.CLeft"),
    [HUD_EDITOR_ELEMENT_D_PAD] = HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_D_PAD, "D-Pad", "DPad", 271, 55, 255, 255, 255, 255, "Buttons.DPad"),
};
static s32 mode, x = 220, y = 40;
static f32 scale = 2.0f;
s32 CVarGetInteger(const char* name, s32 fallback) {
    if (!name) return fallback;
    if (strstr(name, ".Mode")) return mode;
    if (strstr(name, ".Position.X")) return x;
    if (strstr(name, ".Position.Y")) return y;
    return fallback;
}
f32 CVarGetFloat(const char* name, f32 fallback) {
    return name && strstr(name, ".Scale") ? scale : fallback;
}
s16 OTRGetRectDimensionFromLeftEdge(f32 value) { return value - 80; }
s16 OTRGetRectDimensionFromRightEdge(f32 value) { return value + 80; }
u8 ExtInv_GetItemIconSize(u16 item) { return 32; }
static const char sSpiritMedallion[] = "spirit medallion texture";
static s32 sGustJarMedallion = -1;

void* ExtInv_GetItemIcon(u16 item) {
    return item == ITEM_MEDALLION_SPIRIT ? (void*)sSpiritMedallion : (void*)FIRE_TEXTURE;
}
s32 GustJar_GetActiveMedallionItem(void) { return sGustJarMedallion; }
u16 ExtButton_GetDpadItem(s32 form, s32 button) { return DPAD_BUTTON_ITEM_EQUIP(form, button); }
u8 Sw97_IsBowItem(u16 item) { return 0; }
u8 Sw97_IsSlingItem(u16 item) { return 0; }
u8 Sw97_EffectiveElement(u8 sling) { return 0; }
u16 Sw97_ElementIcon(u8 element) { return ITEM_NONE; }
u8 Sw97_ItemHasBombs(u16 item) { return 0; }
u8 SwitchHook_IsDepleted(void) { return 0; }
u8 Nei_HookshotLevel(void) { return 0; }

#include "sword_badge_icon_production.inc"

static void CheckIntegratedBadge(int left, int top, int width) {
    int rectangle = 0;
    const void* texture = NULL;
    for (Gfx* g = commands; g < gfx.overlay.p; ++g) {
        if ((g->words.w0 >> 24) == G_SETTIMG) texture = (const void*)g->words.w1;
        if ((g->words.w0 >> 24) != G_TEXRECT_WIDE) continue;
        /* Movable HUD modes also submit the native sword as a wide rectangle. */
        if (rectangle == 0 && texture != sSwordElementUiIceArt[0].pixels) continue;
        REQUIRE(texture == sSwordElementUiIceArt[rectangle].pixels);
        const int x4 = left * 4 + (rectangle & 1) * width * 2;
        const int y4 = top * 4 + (rectangle >> 1) * width * 2;
        REQUIRE((g->words.w0 & 0xFFFFFF) == x4 + width * 2);
        REQUIRE(g->words.w1 == y4 + width * 2);
        REQUIRE((g[1].words.w0 & 0xFFFFFF) == x4);
        REQUIRE(g[1].words.w1 == y4);
        ++rectangle;
    }
    REQUIRE(rectangle == 4);
}
static void CheckJarBadge(int left, int top, int size, bool wide) {
    const void* texture = NULL;
    int badges = 0;
    for (Gfx* g = commands; g < gfx.overlay.p; ++g) {
        const u32 op = g->words.w0 >> 24;
        if (op == G_SETTIMG) {
            texture = (const void*)g->words.w1;
        }
        if (op != (wide ? G_TEXRECT_WIDE : G_TEXRECT) || texture != sSpiritMedallion) {
            continue;
        }
        if (wide) {
            REQUIRE((g[1].words.w0 & 0xFFFFFF) == left * 4);
            REQUIRE(g[1].words.w1 == top * 4);
            REQUIRE((g->words.w0 & 0xFFFFFF) == (left + size) * 4);
            REQUIRE(g->words.w1 == (top + size) * 4);
        } else {
            REQUIRE(((g->words.w1 >> 12) & 0xFFF) == left * 4);
            REQUIRE((g->words.w1 & 0xFFF) == top * 4);
            REQUIRE(((g->words.w0 >> 12) & 0xFFF) == (left + size) * 4);
            REQUIRE((g->words.w0 & 0xFFF) == (top + size) * 4);
        }
        ++badges;
    }
    if (badges != 1) {
        fprintf(stderr, "Gust Jar badge at %d,%d size %d wide %d: %d. Last texture %p expected %p.\n",
                left, top, size, wide, badges, texture, (const void*)sSpiritMedallion);
    }
    REQUIRE(badges == 1);
}

static void TestGustJar(void) {
    const char* jarTexture = "gust jar texture";
    SET_CUR_FORM_BTN_ITEM(EQUIP_SLOT_C_LEFT, ITEM_GUST_JAR);
    DPAD_BUTTON_ITEM_EQUIP(0, EQUIP_SLOT_D_RIGHT) = ITEM_GUST_JAR;
    sGustJarMedallion = ITEM_MEDALLION_SPIRIT;

    mode = HUD_EDITOR_ELEMENT_MODE_VANILLA;
    Begin();
    Interface_DrawItemIconTexture(&play, (TexturePtr)jarTexture, EQUIP_SLOT_C_LEFT);
    CheckJarBadge(sBCButtonXPositions[EQUIP_SLOT_C_LEFT] + 10, sBCButtonYPositions[EQUIP_SLOT_C_LEFT] + 2, 12,
                  false);
    Begin();
    Interface_Dpad_DrawItemIconTexture(&play, (TexturePtr)jarTexture, EQUIP_SLOT_D_RIGHT);
    CheckJarBadge(sDpadItemIconLeft[EQUIP_SLOT_D_RIGHT] + 7, sDpadItemIconTop[EQUIP_SLOT_D_RIGHT] + 1, 8, false);

    mode = HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT;
    Begin();
    Interface_DrawItemIconTexture(&play, (TexturePtr)jarTexture, EQUIP_SLOT_C_LEFT);
    CheckJarBadge(x + 80 + 20, y + 4, 24, true);
    Begin();
    Interface_Dpad_DrawItemIconTexture(&play, (TexturePtr)jarTexture, EQUIP_SLOT_D_RIGHT);
    CheckJarBadge(x + 80 + (295 - 271) * 2 + 14, y + (63 - 55) * 2 + 2, 16, true);

    mode = HUD_EDITOR_ELEMENT_MODE_HIDDEN;
    Begin();
    Interface_DrawItemIconTexture(&play, (TexturePtr)jarTexture, EQUIP_SLOT_C_LEFT);
    Interface_Dpad_DrawItemIconTexture(&play, (TexturePtr)jarTexture, EQUIP_SLOT_D_RIGHT);
    REQUIRE(Count(G_TEXRECT_WIDE) == 0 && Count(G_TEXRECT) == 0);

    mode = HUD_EDITOR_ELEMENT_MODE_VANILLA;
    sGustJarMedallion = -1;
    Begin();
    Interface_DrawItemIconTexture(&play, (TexturePtr)jarTexture, EQUIP_SLOT_C_LEFT);
    Interface_Dpad_DrawItemIconTexture(&play, (TexturePtr)jarTexture, EQUIP_SLOT_D_RIGHT);
    REQUIRE(Count(G_TEXRECT) == 2);
}

int main(void) {
    memset(&play, 0, sizeof(play));
    memset(&player, 0, sizeof(player));
    memset(&gSaveContext, 0, sizeof(gSaveContext));
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    player.transformation = PLAYER_FORM_HUMAN;
    gSaveContext.save.playerForm = PLAYER_FORM_HUMAN;
    play.interfaceCtx.bAlpha = 123;
    selected = SWORD_ELEMENT_ICE;
    SET_CUR_FORM_BTN_ITEM(EQUIP_SLOT_B, SWORD_ITEM);
    const char* swordTexture = "native sword texture boundary";
    for (mode = HUD_EDITOR_ELEMENT_MODE_MOVABLE_43; mode <= HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT; ++mode) {
        Begin();
        Interface_DrawItemIconTexture(&play, (TexturePtr)swordTexture, EQUIP_SLOT_B);
        const int offset = mode == HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT ? -80 :
                           mode == HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT ? 80 : 0;
        CheckIntegratedBadge(x + offset + 40, y - 4, 24);
        REQUIRE(GET_CUR_FORM_BTN_ITEM(EQUIP_SLOT_B) == SWORD_ITEM);
        REQUIRE(hudEditorActiveElement == HUD_EDITOR_ELEMENT_NONE);
    }
    mode = HUD_EDITOR_ELEMENT_MODE_VANILLA;
    Begin();
    Interface_DrawItemIconTexture(&play, (TexturePtr)swordTexture, EQUIP_SLOT_B);
    CheckIntegratedBadge(187, 15, 12);
    mode = HUD_EDITOR_ELEMENT_MODE_HIDDEN;
    Begin();
    Interface_DrawItemIconTexture(&play, (TexturePtr)swordTexture, EQUIP_SLOT_B);
    REQUIRE(Count(G_TEXRECT_WIDE) == 0 && Count(G_TEXRECT) == 0);
    mode = HUD_EDITOR_ELEMENT_MODE_VANILLA;
    SET_CUR_FORM_BTN_ITEM(EQUIP_SLOT_B, ITEM_BOW);
    Begin();
    Interface_DrawItemIconTexture(&play, (TexturePtr)swordTexture, EQUIP_SLOT_B);
    REQUIRE(Count(G_TEXRECT_WIDE) == 0);
    TestGustJar();
    puts("PASS Gust Jar badge attachment: C-button and D-pad, default and 2x edited placement, hidden and Wind");
    puts("PASS sword HUD integration: real MM icon/HUD editor, 3 anchors, 2x scale, vanilla/hidden/temp-bow states");
}
