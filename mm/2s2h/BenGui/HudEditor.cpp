#include "HudEditor.h"
#include "macros.h"
#include "2s2h/ShipInit.hpp"
#include "../../../combo/hud/CurrentSeasonHudControls.h"
#include "../../../combo/hud/DungeonKeyHud.h"
#include "../../../combo/hud/HudLayoutEditor.h"
#include "../../../combo/hud/MMTitleCardLayout.h"
#include "../../../combo/hud/MagicMeterGeometry.h"
#include "gui/UiVisibility.h"
#include <algorithm>
#include <cmath>
#include <iterator>

extern "C" {
#include "mods/extended_inventory.h"
}

extern "C" int16_t OTRGetRectDimensionFromLeftEdge(float v);
extern "C" int16_t OTRGetRectDimensionFromRightEdge(float v);
extern PlayState* gPlayState;
#ifdef COMBO_BUILD
bool Combo_MmIsForeground();
#endif

HudEditorElementID hudEditorActiveElement = HUD_EDITOR_ELEMENT_NONE;
HudEditorElementMode hudEditorOverrideNextElemMode = HUD_EDITOR_ELEMENT_MODE_NONE;

// clang-format off
HudEditorElement hudEditorElements[HUD_EDITOR_ELEMENT_MAX] = {
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_B, "B Button", "B", 167, 17, 100, 255, 120, 255, "Buttons.B"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_C_LEFT, "C-Left Button", "CLeft", 227, 18, 255, 240, 0, 255, "Buttons.CLeft"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_C_DOWN, "C-Down Button", "CDown", 249, 34, 255, 240, 0, 255, "Buttons.CDown"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_C_RIGHT, "C-Right Button", "CRight", 271, 18, 255, 240, 0, 255, "Buttons.CRight"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_A, "A Button", "A", 191, 18, 100, 200, 255, 255, "Buttons.A"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_C_UP, "C-Up Button", "CUp", 254, 16, 255, 240, 0, 255, HUD_EDITOR_NO_COSMETIC),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_D_PAD, "D-Pad", "DPad", 271, 55, 255, 255, 255, 255, "Buttons.DPad"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_MINIMAP, "Minimap", "Minimap", 295, 220, 0, 255, 255, 160, "HUD.Minimap"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_START, "Start Button", "Start", 136, 17, 255, 130, 60, 255, "Buttons.Start"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_CARROT, "Horse Carrots", "Carrots", 160, 64, 236, 92, 41, 255, HUD_EDITOR_NO_COSMETIC),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_CLOCK, "Three Day Clock", "Clock", 160, 206, 255, 255, 255, 255, HUD_EDITOR_NO_COSMETIC),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_HEARTS, "Hearts", "Hearts", 30, 26, 255, 70, 50, 255, "HUD.Hearts"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_MAGIC_METER, "Magic", "Magic", 18, 34, 0, 200, 0, 255, "HUD.Magic"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_TIMERS, "Timers", "Timers", 26, 46, 255, 255, 255, 255, HUD_EDITOR_NO_COSMETIC),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_TIMERS_MOON_CRASH, "Timer - Skull Kid", "SkullKidTimer", 115, 200, 255, 255, 255, 255, HUD_EDITOR_NO_COSMETIC),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_MINIGAME_COUNTER, "Minigames", "Minigames", 20, 67, 255, 255, 255, 255, HUD_EDITOR_NO_COSMETIC),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_RUPEE_COUNTER, "Rupees", "Rupees", 26, 206, 200, 255, 100, 255, "HUD.RupeeIcon"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_KEY_COUNTER, "Keys", "Keys", 26, 190, 255, 255, 255, 255, "HUD.SmallKey"),
    HUD_EDITOR_ELEMENT(HUD_EDITOR_ELEMENT_SKULLTULA_COUNTER, "Skulltulas", "Skulltulas", 26, 190, 255, 255, 255, 255, HUD_EDITOR_NO_COSMETIC),
};
// clang-format on

// Allows specifying an override mode to the next active element.
// Must be called again with HUD_EDITOR_ELEMENT_MODE_NONE when done overriding.
extern "C" void HudEditor_OverrideNextElementMode(HudEditorElementMode mode) {
    hudEditorOverrideNextElemMode = mode;
}

extern "C" bool HudEditor_ShouldOverrideDraw() {
    return hudEditorActiveElement != HUD_EDITOR_ELEMENT_NONE &&
           (hudEditorOverrideNextElemMode != HUD_EDITOR_ELEMENT_MODE_NONE
                ? hudEditorOverrideNextElemMode
                : CVarGetInteger(hudEditorElements[hudEditorActiveElement].modeCvar,
                                 HUD_EDITOR_ELEMENT_MODE_VANILLA)) != HUD_EDITOR_ELEMENT_MODE_VANILLA;
}

extern "C" void HudEditor_SetActiveElement(HudEditorElementID id) {
    hudEditorActiveElement = id;
}

extern "C" bool HudEditor_IsActiveElementHidden() {
    return hudEditorActiveElement != HUD_EDITOR_ELEMENT_NONE &&
           (hudEditorOverrideNextElemMode != HUD_EDITOR_ELEMENT_MODE_NONE
                ? hudEditorOverrideNextElemMode
                : CVarGetInteger(hudEditorElements[hudEditorActiveElement].modeCvar,
                                 HUD_EDITOR_ELEMENT_MODE_VANILLA)) == HUD_EDITOR_ELEMENT_MODE_HIDDEN;
}

extern "C" f32 HudEditor_GetActiveElementScale() {
    return (hudEditorActiveElement != HUD_EDITOR_ELEMENT_NONE &&
            hudEditorOverrideNextElemMode == HUD_EDITOR_ELEMENT_MODE_NONE)
               ? CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f)
               : 1.0f;
}

extern "C" void HudEditor_ModifyRectPosValuesFromBase(s16 baseX, s16 baseY, s16* rectLeft, s16* rectTop) {
    s16 offsetFromBaseX = *rectLeft - baseX;
    s16 offsetFromBaseY = *rectTop - baseY;
    *rectLeft = baseX + (offsetFromBaseX * CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f));
    *rectTop = baseY + (offsetFromBaseY * CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f));
}

void HudEditor_ModifyRectPosValuesFloat(f32* rectLeft, f32* rectTop) {
    f32 offsetFromBaseX = *rectLeft - hudEditorElements[hudEditorActiveElement].defaultX;
    f32 offsetFromBaseY = *rectTop - hudEditorElements[hudEditorActiveElement].defaultY;
    *rectLeft = CVarGetInteger(hudEditorElements[hudEditorActiveElement].xCvar,
                               hudEditorElements[hudEditorActiveElement].defaultX) +
                (offsetFromBaseX * CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f));
    *rectTop = CVarGetInteger(hudEditorElements[hudEditorActiveElement].yCvar,
                              hudEditorElements[hudEditorActiveElement].defaultY) +
               (offsetFromBaseY * CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f));

    if (CVarGetInteger(hudEditorElements[hudEditorActiveElement].modeCvar, HUD_EDITOR_ELEMENT_MODE_VANILLA) ==
        HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT) {
        *rectLeft = OTRGetRectDimensionFromLeftEdge(*rectLeft);
    } else if (CVarGetInteger(hudEditorElements[hudEditorActiveElement].modeCvar, HUD_EDITOR_ELEMENT_MODE_VANILLA) ==
               HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT) {
        *rectLeft = OTRGetRectDimensionFromRightEdge(*rectLeft);
    }
}

extern "C" void HudEditor_ModifyRectPosValues(s16* rectLeft, s16* rectTop) {
    f32 newLeft = *rectLeft;
    f32 newTop = *rectTop;

    HudEditor_ModifyRectPosValuesFloat(&newLeft, &newTop);

    *rectLeft = (s16)newLeft;
    *rectTop = (s16)newTop;
}

extern "C" void HudEditor_ModifyRectSizeValues(s16* rectWidth, s16* rectHeight) {
    *rectWidth *= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
    *rectHeight *= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
}

extern "C" void HudEditor_ModifyTextureStepValues(s16* dsdx, s16* dtdy) {
    *dsdx /= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
    *dtdy /= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
}

// Modify matrix values based on the identity matrix (0,0) centered on the screen
extern "C" void HudEditor_ModifyMatrixValues(f32* transX, f32* transY) {
    *transX = ((f32)SCREEN_WIDTH / 2) + *transX;
    *transY = ((f32)SCREEN_HEIGHT / 2) - *transY;

    HudEditor_ModifyRectPosValuesFloat(transX, transY);

    *transX = *transX - ((f32)SCREEN_WIDTH / 2);
    *transY = ((f32)SCREEN_HEIGHT / 2) - *transY;
}

extern "C" void HudEditor_ModifyKaleidoEquipAnimValues(s16* ulx, s16* uly, s16* shrinkRate) {
    // Kaleido values are a multiple of 10 on the identity matrix
    // Normalize them before passing to the modify matrix
    f32 transX = *ulx / 10;
    f32 transY = *uly / 10;

    HudEditor_ModifyMatrixValues(&transX, &transY);

    *ulx = transX * 10;
    *uly = transY * 10;

    float scale = CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
    // 320 is the vanilla start size, and 280 is the vanilla end size (or 160 for dpad)
    // So we apply the scale to 280 and subtract to get the shrink rate
    int16_t endAnimSize = hudEditorActiveElement == HUD_EDITOR_ELEMENT_D_PAD ? 160 : 280;
    *shrinkRate = 320 - (s16)(endAnimSize * scale);
}

extern "C" void HudEditor_ModifyDrawValuesFromBase(s16 baseX, s16 baseY, s16* rectLeft, s16* rectTop, s16* rectWidth,
                                                   s16* rectHeight, s16* dsdx, s16* dtdy) {
    HudEditor_ModifyRectPosValuesFromBase(baseX, baseY, rectLeft, rectTop);

    *rectWidth *= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
    *rectHeight *= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
    *dsdx /= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
    *dtdy /= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
}

extern "C" void HudEditor_ModifyDrawValues(s16* rectLeft, s16* rectTop, s16* rectWidth, s16* rectHeight, s16* dsdx,
                                           s16* dtdy) {
    HudEditor_ModifyRectPosValues(rectLeft, rectTop);

    *rectWidth *= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
    *rectHeight *= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
    *dsdx /= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
    *dtdy /= CVarGetFloat(hudEditorElements[hudEditorActiveElement].scaleCvar, 1.0f);
}

namespace {
using namespace Combo::HudLayout;

struct LayoutSample {
    HudEditorElementID element;
    Rect bounds;
};

// Native sizes and offsets of representative elements. Live rectangles use the current game data.
constexpr LayoutSample kLayoutSamples[] = {
    { HUD_EDITOR_ELEMENT_HEARTS, { 24, 20, 36, 12 } },
    { HUD_EDITOR_ELEMENT_MAGIC_METER, { 18, 34, 64, 16 } },
    { HUD_EDITOR_ELEMENT_A, { 190, 23, 45, 45 } },
    { HUD_EDITOR_ELEMENT_B, { 167, 17, 29, 29 } },
    { HUD_EDITOR_ELEMENT_C_UP, { 247, 16, 32, 16 } },
    { HUD_EDITOR_ELEMENT_C_LEFT, { 227, 18, 27, 27 } },
    { HUD_EDITOR_ELEMENT_C_DOWN, { 249, 34, 27, 27 } },
    { HUD_EDITOR_ELEMENT_C_RIGHT, { 271, 18, 27, 27 } },
    { HUD_EDITOR_ELEMENT_D_PAD, { 271, 55, 32, 32 } },
    { HUD_EDITOR_ELEMENT_START, { 130, 17, 38, 22 } },
    { HUD_EDITOR_ELEMENT_MINIMAP, { 223, 166, 72, 54 } },
    { HUD_EDITOR_ELEMENT_RUPEE_COUNTER, { 26, 206, 40, 16 } },
    { HUD_EDITOR_ELEMENT_KEY_COUNTER, { 26, 190, 24, 16 } },
    { HUD_EDITOR_ELEMENT_TIMERS, { 26, 46, 86, 18 } },
    { HUD_EDITOR_ELEMENT_TIMERS_MOON_CRASH, { 115, 200, 86, 18 } },
    { HUD_EDITOR_ELEMENT_MINIGAME_COUNTER, { 20, 67, 62, 16 } },
    { HUD_EDITOR_ELEMENT_CARROT, { 110, 56, 96, 16 } },
    { HUD_EDITOR_ELEMENT_CLOCK, { 96, 168, 128, 55 } },
    { HUD_EDITOR_ELEMENT_SKULLTULA_COUNTER, { 20, 187, 39, 19 } },
};
static_assert(std::size(kLayoutSamples) == HUD_LAYOUT_SKULLTULAS + 1);

const LayoutSample* GetLayoutSample(HudLayoutId id) {
    const auto index = static_cast<unsigned>(id);
    return index < std::size(kLayoutSamples) ? &kLayoutSamples[index] : nullptr;
}

Rect ResolveLayoutRect(const HudEditorElement& element, Rect rect, bool keyStrip = false) {
    const auto previous = hudEditorActiveElement;
    hudEditorActiveElement = element.id;
    const float scale = CVarGetFloat(element.scaleCvar, 1.0f);
    if (element.id == HUD_EDITOR_ELEMENT_MINIMAP) {
        // Minimap room textures subtract their unscaled dimensions from their configured corner.
        float x = element.defaultX;
        float y = element.defaultY;
        HudEditor_ModifyRectPosValuesFloat(&x, &y);
        rect.x += x - element.defaultX;
        rect.y += y - element.defaultY;
    } else if (keyStrip) {
        float x = element.defaultX;
        float y = element.defaultY;
        HudEditor_ModifyRectPosValuesFloat(&x, &y);
        rect.x = x - DUNGEON_KEY_STRIP_ICON_OFFSET;
        rect.y = y;
    } else {
        HudEditor_ModifyRectPosValuesFloat(&rect.x, &rect.y);
    }
    hudEditorActiveElement = previous;
    if (!keyStrip) {
        rect.width *= scale;
        rect.height *= scale;
    }
    return rect;
}

std::optional<Element> DescribeLayoutElement(HudLayoutId id, const Rect* live) {
    if (id == HUD_LAYOUT_MAP_TITLE || id == HUD_LAYOUT_BOSS_TITLE) {
        const bool boss = id == HUD_LAYOUT_BOSS_TITLE;
        const int dx = MmTitleCard_OffsetX(id), dy = MmTitleCard_OffsetY(id);
        // Offer samples even when no title is currently visible. Both games'
        // native coordinate system is centered at x=160.
        const Rect sample = boss ? Rect{ 80.f + dx, 162.f + dy, 160.f, 32.f }
                                 : Rect{ 40.f + dx, 108.f + dy, 240.f, 24.f };
        return Element{ boss ? "Boss Title" : "Area Title", live ? *live : sample,
                        Position{ MmTitleCard_XKey(id), MmTitleCard_YKey(id), nullptr, dx, dy, 0 } };
    }
    const auto* sample = GetLayoutSample(id);
    if (!sample) {
        return std::nullopt;
    }
    const auto& element = hudEditorElements[sample->element];
    auto mode = CVarGetInteger(element.modeCvar, HUD_EDITOR_ELEMENT_MODE_VANILLA);
    if (mode == HUD_EDITOR_ELEMENT_MODE_HIDDEN) {
        return std::nullopt;
    }
    const bool vanilla = mode == HUD_EDITOR_ELEMENT_MODE_VANILLA;
    const bool strip = id == HUD_LAYOUT_KEYS && CVarGetInteger(DUNGEON_KEY_HUD_STRIP_CVAR, 0) != 0;
    const bool stripRight = strip && CVarGetInteger(DUNGEON_KEY_HUD_RIGHT_CVAR, 0) != 0;
    const bool secondHeartRow = gSaveContext.save.saveInfo.playerData.healthCapacity > 0xA0;
    Rect rect = sample->bounds;
    if (id == HUD_LAYOUT_MAGIC || id == HUD_LAYOUT_MINIGAME || id == HUD_LAYOUT_TIMER) {
        rect.y += secondHeartRow ? 8.0f : 0.0f;
    }
    if (id == HUD_LAYOUT_MAGIC) {
        rect.width = 16 + MagicMeter_BarWidth(std::max<int>(48, gSaveContext.magicCapacity));
    }
    if (id == HUD_LAYOUT_TIMER && gPlayState && gPlayState->interfaceCtx.minigameState != MINIGAME_STATE_NONE &&
        gPlayState->interfaceCtx.magicAlpha != 255) {
        // The native timer moves above the usual HUD rows in these minigames.
        rect.y = 22;
    }
    int x = element.defaultX;
    int y = element.defaultY;
    if (strip) {
        rect.width = DUNGEON_KEY_STRIP_WIDTH;
        rect.x = stripRight ? OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH) - rect.width
                            : OTRGetRectDimensionFromLeftEdge(0);
        rect.y = DUNGEON_KEY_STRIP_DEFAULT_TOP;
    }
    if (vanilla) {
        mode = HUD_EDITOR_ELEMENT_MODE_MOVABLE_43;
        if (strip) {
            mode = stripRight ? HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT : HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT;
            x = DUNGEON_KEY_STRIP_ICON_OFFSET + (stripRight ? SCREEN_WIDTH - DUNGEON_KEY_STRIP_WIDTH : 0);
            y = DUNGEON_KEY_STRIP_DEFAULT_TOP;
        } else if (id == HUD_LAYOUT_CARROTS && live) {
            // The horse-racing camera places the vanilla carrots lower than the movable render path.
            y += std::lround(live->y - rect.y);
        } else if (id == HUD_LAYOUT_TIMER && live) {
            // Postman's minigame uses a different vanilla timer position from general timers.
            x += std::lround(live->x - rect.x);
            y += std::lround(live->y - rect.y);
        }
    } else {
        x = CVarGetInteger(element.xCvar, x);
        y = CVarGetInteger(element.yCvar, y);
        if (!live) {
            rect = ResolveLayoutRect(element, rect, strip);
        }
    }
    const char* name = id == HUD_LAYOUT_TIMER ? "Timers (minigames and hazards)" : element.name;
    return Element{ name, live ? *live : rect, Position{ element.xCvar, element.yCvar, element.modeCvar, x, y, mode } };
}

bool CanEditLayout() {
#ifdef COMBO_BUILD
    if (!Combo_MmIsForeground()) {
        return false;
    }
#endif
    return gPlayState != nullptr && gSaveContext.gameMode == GAMEMODE_NORMAL;
}
} // namespace

Combo::HudLayout::Editor& MmHudLayout_GetEditor() {
    static Combo::HudLayout::Editor editor{ DescribeLayoutElement,
                                            CanEditLayout,
                                            [] {
                                                return Seasons_HasRod() ? static_cast<int>(Seasons_GetSeason()) : -1;
                                            },
                                            1,
                                            "gNotifications.Position",
                                            "gNotifications.Size" };
    return editor;
}

void MmHudLayout_StopEditing() {
    MmHudLayout_GetEditor().Stop();
}

extern "C" bool MmHudLayout_IsEditing(void) {
    return MmHudLayout_GetEditor().IsEditing();
}

extern "C" void MmHudLayout_BeginFrame(void) {
    MmHudLayout_GetEditor().BeginFrame();
}

extern "C" void MmHudLayout_Record(HudLayoutId id, float x, float y, float width, float height) {
    if (MmHudLayout_IsEditing() && !UiVisibility_IsHidden() &&
        hudEditorOverrideNextElemMode == HUD_EDITOR_ELEMENT_MODE_NONE) {
        MmHudLayout_GetEditor().Record(id, { x, y, width, height });
    }
}

extern "C" void HudEditor_RecordLayoutRect(HudLayoutId id, f32 x, f32 y, f32 width, f32 height) {
    if (!MmHudLayout_IsEditing()) {
        return;
    }
    const auto* sample = GetLayoutSample(id);
    if (!sample) {
        return;
    }
    const auto& element = hudEditorElements[sample->element];
    const auto mode = CVarGetInteger(element.modeCvar, HUD_EDITOR_ELEMENT_MODE_VANILLA);
    if (mode == HUD_EDITOR_ELEMENT_MODE_HIDDEN) {
        return;
    }
    const Rect base{ x, y, width, height };
    const Rect rect = mode == HUD_EDITOR_ELEMENT_MODE_VANILLA ? base : ResolveLayoutRect(element, base);
    MmHudLayout_Record(id, rect.x, rect.y, rect.width, rect.height);
}

const char* modeNames[] = {
    "Vanilla (4:3)", "Hidden", "Movable (Align Center)", "Movable (Align Left)", "Movable (Align Right)",
};

const char* presetNames[] = {
    "Vanilla (4:3)",
    "Hidden",
    "Widescreen",
};

static CosmeticOption& HudEditor_GetCosmeticOption(const char* cosmeticOptionId) {
    return cosmeticOptions.at(cosmeticOptionId);
}

namespace HudEditor {
enum Presets {
    VANILLA,
    HIDDEN,
    WIDESCREEN,
};
};

void HudEditorWindow::DrawElement() {
    MmHudLayout_GetEditor().DrawStartButton();
    if (CurrentSeasonHud::DrawPlacementControls()) {
        Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
    }
    static HudEditor::Presets preset = HudEditor::Presets::VANILLA;
    if (UIWidgets::Combobox("Preset", &preset, presetNames)) {
        for (int i = HUD_EDITOR_ELEMENT_B; i < HUD_EDITOR_ELEMENT_MAX; i++) {
            CVarClear(hudEditorElements[i].xCvar);
            CVarClear(hudEditorElements[i].yCvar);
            CVarClear(hudEditorElements[i].scaleCvar);
            CVarClear(hudEditorElements[i].modeCvar);
            // Also clear cosmetic colors for elements with mappings
            if (hudEditorElements[i].cosmeticOptionId != nullptr) {
                CosmeticOption& cosmeticElement = HudEditor_GetCosmeticOption(hudEditorElements[i].cosmeticOptionId);
                CVarClear(cosmeticElement.colorCvar);
                CVarClear(cosmeticElement.colorChangedCvar);
                ShipInit::Init(cosmeticElement.colorCvar);
                ShipInit::Init(cosmeticElement.colorChangedCvar);
            }
        }

        switch (preset) {
            case HudEditor::Presets::HIDDEN: {
                for (int i = HUD_EDITOR_ELEMENT_B; i < HUD_EDITOR_ELEMENT_MAX; i++) {
                    CVarSetInteger(hudEditorElements[i].modeCvar, HUD_EDITOR_ELEMENT_MODE_HIDDEN);
                }
                break;
            }
            case HudEditor::Presets::WIDESCREEN: {
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_B].modeCvar, HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_C_LEFT].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_C_DOWN].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_C_RIGHT].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_A].modeCvar, HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_C_UP].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_D_PAD].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_MINIMAP].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_START].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_RIGHT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_CARROT].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_43);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_CLOCK].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_43);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_HEARTS].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_MAGIC_METER].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_TIMERS].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_TIMERS_MOON_CRASH].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_43);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_MINIGAME_COUNTER].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_RUPEE_COUNTER].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_KEY_COUNTER].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT);
                CVarSetInteger(hudEditorElements[HUD_EDITOR_ELEMENT_SKULLTULA_COUNTER].modeCvar,
                               HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT);
                break;
            }
        }
        Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
    }

    for (int i = HUD_EDITOR_ELEMENT_B; i < HUD_EDITOR_ELEMENT_MAX; i++) {
        ImGui::PushID(hudEditorElements[i].name);
        ImGui::SeparatorText(hudEditorElements[i].name);

        // Color picker - only enabled if this element has a cosmetic counterpart
        bool hasCosmeticMapping = hudEditorElements[i].cosmeticOptionId != nullptr;

        if (hasCosmeticMapping) {
            CosmeticOption& cosmeticElement = HudEditor_GetCosmeticOption(hudEditorElements[i].cosmeticOptionId);
            bool colorChanged = CVarGetInteger(cosmeticElement.colorChangedCvar, false);
            float defaultColor[4] = { cosmeticElement.defaultR / 255.0f, cosmeticElement.defaultG / 255.0f,
                                      cosmeticElement.defaultB / 255.0f, cosmeticElement.defaultA / 255.0f };
            float color[4] = { defaultColor[0], defaultColor[1], defaultColor[2], defaultColor[3] };

            if (colorChanged) {
                Color_RGBA8 changedColor = CVarGetColor(cosmeticElement.colorCvar, {});
                color[0] = (float)changedColor.r / 255;
                color[1] = (float)changedColor.g / 255;
                color[2] = (float)changedColor.b / 255;
                color[3] = (float)changedColor.a / 255;
            }

            if (ImGui::ColorEdit3("Color", color, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
                Color_RGBA8 colorSelected;
                colorSelected.r = static_cast<uint8_t>(color[0] * 255.0f);
                colorSelected.g = static_cast<uint8_t>(color[1] * 255.0f);
                colorSelected.b = static_cast<uint8_t>(color[2] * 255.0f);
                colorSelected.a = static_cast<uint8_t>(255.0f);

                CVarSetColor(cosmeticElement.colorCvar, colorSelected);
                CVarSetInteger(cosmeticElement.colorChangedCvar, true);
                ShipInit::Init(cosmeticElement.colorCvar);
                ShipInit::Init(cosmeticElement.colorChangedCvar);
                Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
            }
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_REFRESH)) {
                CVarClear(cosmeticElement.colorCvar);
                CVarClear(cosmeticElement.colorChangedCvar);
                ShipInit::Init(cosmeticElement.colorCvar);
                ShipInit::Init(cosmeticElement.colorChangedCvar);
                Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
            }
        } else {
            // Disabled color picker for elements without cosmetic mappings
            ImGui::BeginDisabled();
            float defaultColor[4] = { hudEditorElements[i].defaultR / 255.0f, hudEditorElements[i].defaultG / 255.0f,
                                      hudEditorElements[i].defaultB / 255.0f, hudEditorElements[i].defaultA / 255.0f };
            ImGui::ColorEdit3("Color", defaultColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("%s", "Color customization is not yet available for this element.");
            }
            ImGui::SameLine();
            ImGui::Button(ICON_FA_REFRESH);
            ImGui::EndDisabled();
        }
        ImGui::SameLine();
        if (UIWidgets::CVarCombobox("Mode", hudEditorElements[i].modeCvar, modeNames,
                                    { .labelPosition = UIWidgets::LabelPosition::None })) {
            CVarClear(hudEditorElements[i].xCvar);
            CVarClear(hudEditorElements[i].yCvar);
            CVarClear(hudEditorElements[i].scaleCvar);
        }
        if (CVarGetInteger(hudEditorElements[i].modeCvar, HUD_EDITOR_ELEMENT_MODE_VANILLA) >=
            HUD_EDITOR_ELEMENT_MODE_MOVABLE_43) {
            if (ImGui::BeginTable("##table", 3,
                                  ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_NoBordersInBody |
                                      ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextColumn();
                UIWidgets::CVarSliderInt("X", hudEditorElements[i].xCvar,
                                         {
                                             .showAdjustmentButtons = false,
                                             .format = "X: %d",
                                             .min = -10,
                                             .max = 330,
                                             .defaultValue = hudEditorElements[i].defaultX,
                                             .labelPosition = UIWidgets::LabelPosition::None,
                                         });
                ImGui::TableNextColumn();
                UIWidgets::CVarSliderInt("Y", hudEditorElements[i].yCvar,
                                         {
                                             .showAdjustmentButtons = false,
                                             .format = "Y: %d",
                                             .min = -10,
                                             .max = 250,
                                             .defaultValue = hudEditorElements[i].defaultY,
                                             .labelPosition = UIWidgets::LabelPosition::None,
                                         });
                ImGui::TableNextColumn();
                UIWidgets::CVarSliderFloat("Scale", hudEditorElements[i].scaleCvar,
                                           {
                                               .showAdjustmentButtons = false,
                                               .format = "Scale: %.2f",
                                               .min = 0.25f,
                                               .max = 4.0f,
                                               .defaultValue = 1.0f,
                                               .labelPosition = UIWidgets::LabelPosition::None,
                                           });
                ImGui::EndTable();
            }
        }
        ImGui::PopID();
    }
}
