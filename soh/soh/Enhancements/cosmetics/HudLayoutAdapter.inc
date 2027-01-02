#include "../../../../combo/gui/UiVisibility.h"
#include "../../../../combo/hud/DungeonKeyHud.h"
#include "../../../../combo/hud/HudLayoutEditor.h"
#include "../../../../combo/hud/MagicMeterGeometry.h"
#include "cosmeticsTypes.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>

extern "C" {
#include "functions.h"
#include "mods/extended_inventory.h"
#include "regs.h"
#include "variables.h"
#include "z64interface.h"

float OTRGetDimensionFromLeftEdge(float v);
float OTRGetDimensionFromRightEdge(float v);
}

#ifdef COMBO_BUILD
bool Combo_OotIsForeground(void);
#endif

namespace {
using Combo::HudLayout::Editor;
using Combo::HudLayout::Element;
using Combo::HudLayout::Rect;

enum class VerticalMargin { None, Top, Bottom };

struct HudControl {
    const char* name;
    const char* xCvar;
    const char* yCvar;
    const char* modeCvar;
    const char* marginCvar;
    Rect defaultRect;
    PosType defaultMode;
    VerticalMargin verticalMargin;
};

#define OOT_HUD_CONTROL(name, key, marginKey, anchor, verticalMargin, x, y, width, height)       \
    {                                                                                            \
        name, CVAR_COSMETIC("HUD." key ".PosX"), CVAR_COSMETIC("HUD." key ".PosY"),              \
            CVAR_COSMETIC("HUD." key ".PosType"), CVAR_COSMETIC("HUD." marginKey ".UseMargins"), \
            { x, y, width, height }, anchor, VerticalMargin::verticalMargin                      \
    }

constexpr HudControl kOotHudControls[] = {
    OOT_HUD_CONTROL("Hearts", "HeartsCount", "Hearts", ANCHOR_LEFT, Top, 30, 26, 0, 0),
    OOT_HUD_CONTROL("Magic", "MagicBar", "MagicBar", ANCHOR_LEFT, Top, 18, 34, 64, 16),
    OOT_HUD_CONTROL("A Button", "AButton", "AButton", ANCHOR_RIGHT, Top, A_BUTTON_X + 8, A_BUTTON_Y + 8, 29, 29),
    OOT_HUD_CONTROL("B Button", "BButton", "BButton", ANCHOR_RIGHT, Top, B_BUTTON_X, B_BUTTON_Y, 30, 30),
    OOT_HUD_CONTROL("C-Up Button", "CUpButton", "CUpButton", ANCHOR_RIGHT, Top, C_UP_BUTTON_X, C_UP_BUTTON_Y, 16, 16),
    OOT_HUD_CONTROL("C-Left Button", "CLeftButton", "CLeftButton", ANCHOR_RIGHT, Top, C_LEFT_BUTTON_X, C_LEFT_BUTTON_Y,
                    27, 27),
    OOT_HUD_CONTROL("C-Down Button", "CDownButton", "CDownButton", ANCHOR_RIGHT, Top, C_DOWN_BUTTON_X, C_DOWN_BUTTON_Y,
                    27, 27),
    OOT_HUD_CONTROL("C-Right Button", "CRightButton", "CRightButton", ANCHOR_RIGHT, Top, C_RIGHT_BUTTON_X,
                    C_RIGHT_BUTTON_Y, 27, 27),
    OOT_HUD_CONTROL("D-pad", "Dpad", "Dpad", ANCHOR_RIGHT, Top, DPAD_X - 8, DPAD_Y - 8, 48, 48),
    OOT_HUD_CONTROL("Start Button", "StartButton", "StartButton", ANCHOR_RIGHT, Top, 132, 16, 24, 24),
    OOT_HUD_CONTROL("Minimap", "Minimap", "Minimap", ANCHOR_RIGHT, Bottom, 204, 140, 96, 85),
    OOT_HUD_CONTROL("Rupees", "Rupees", "Rupees", ANCHOR_LEFT, Bottom, 26, 206, 40, 16),
    OOT_HUD_CONTROL("Small Keys", "SmallKey", "SmallKey", ANCHOR_LEFT, Bottom, 26, 190, 24, 16),
    OOT_HUD_CONTROL("Minigame and Hazard Timer", "Timers", "Timers", ANCHOR_LEFT, None, 26, 46, 60, 18),
    {}, // OoT uses the same placement for minigame and hazard timers.
    OOT_HUD_CONTROL("Archery Score", "ArcheryScore", "ArcheryScore", ANCHOR_RIGHT, None, 150, 54, 62, 18),
    OOT_HUD_CONTROL("Horse Carrots", "Carrots", "Carrots", ANCHOR_NONE, None, 110, 56, 96, 16),
    {}, // Three-Day Clock
    {}, // Skulltula Counter
    OOT_HUD_CONTROL("Stone of Agony", "VisualSoA", "VisualSoA", ANCHOR_LEFT, Top, 26, 60, 24, 24),
    OOT_HUD_CONTROL("Gameplay Timer", "IGT", "IGT", ANCHOR_LEFT, None, 23, 72, 89, 17),
    OOT_HUD_CONTROL("Area Title", "TitleCard.Map", "TitleCard.Map", ANCHOR_NONE, None, 40, 176, 240, 24),
    OOT_HUD_CONTROL("Boss Title", "TitleCard.Boss", "TitleCard.Boss", ANCHOR_NONE, None, 80, 162, 160, 32),
    OOT_HUD_CONTROL("Enemy Health", "EnemyHealthBar", "EnemyHealthBar", ANCHOR_NONE, None, 120, 74, 80, 12),
    {}, // Current Season Graphic is positioned by the shared editor.
    {}, // Music notification is positioned by the shared editor.
    {}, // Item notification is positioned by the shared editor.
};
#undef OOT_HUD_CONTROL
static_assert(std::size(kOotHudControls) == HUD_LAYOUT_COUNT);

float OotHudEdge(int mode) {
    if (mode == ANCHOR_LEFT) {
        return OTRGetDimensionFromLeftEdge(0);
    }
    if (mode == ANCHOR_RIGHT) {
        return OTRGetDimensionFromRightEdge(0);
    }
    return 0;
}

bool CanEditOotHudLayout() {
#ifdef COMBO_BUILD
    if (!Combo_OotIsForeground()) {
        return false;
    }
#endif
    return gPlayState != nullptr && gGameInfo != nullptr && gPlayState->state.running &&
           gSaveContext.gameMode == GAMEMODE_NORMAL && gPlayState->transitionTrigger == TRANS_TRIGGER_OFF &&
           gPlayState->transitionMode == TRANS_MODE_OFF && gPlayState->gameOverCtx.state == GAMEOVER_INACTIVE &&
           !CVarGetInteger(CVAR_SETTING("DisableChanges"), 0);
}

std::optional<Element> DescribeOotHud(HudLayoutId id, const Rect* live) {
    const HudControl& control = kOotHudControls[id];
    if (!control.name || (id == HUD_LAYOUT_GAMEPLAY_TIMER && IS_SPEEDRUN)) {
        return std::nullopt;
    }
    const int storedMode = CVarGetInteger(control.modeCvar, ORIGINAL_LOCATION);
    const int storedX = CVarGetInteger(control.xCvar, 0);
    const int storedY = CVarGetInteger(control.yCvar, 0);
    if (id == HUD_LAYOUT_ENEMY_HEALTH) {
        Rect sample = control.defaultRect;
        if (CVarGetInteger(CVAR_COSMETIC("HUD.EnemyHealthBar.Width.Changed"), 0)) {
            sample.width = 16 + CVarGetInteger(CVAR_COSMETIC("HUD.EnemyHealthBar.Width.Value"), 64);
        }
        sample.x = 160 - sample.width / 2 + storedX;
        if (storedMode == ENEMYHEALTH_ANCHOR_TOP) {
            sample.y = 0;
        } else if (storedMode == ENEMYHEALTH_ANCHOR_BOTTOM) {
            sample.y = 240 - sample.height;
        }
        sample.y += storedY;
        return Element{ control.name,
                        live ? *live : sample,
                        { control.xCvar, control.yCvar, control.modeCvar, storedX, storedY, storedMode } };
    }
    if (storedMode == HIDDEN || storedMode < ORIGINAL_LOCATION || storedMode > ANCHOR_TO_LIFE_METER ||
        (storedMode == ANCHOR_TO_LIFE_METER && id != HUD_LAYOUT_MAGIC)) {
        return std::nullopt;
    }

    Rect sample = control.defaultRect;
    int defaultMode = control.defaultMode;
    float positionOffsetX = 0;
    float positionOffsetY = 0;
    bool keepVanillaMargins = true;
    const bool useMargins = CVarGetInteger(control.marginCvar, 0) != 0;
    const int leftMargin = useMargins ? CVarGetInteger(CVAR_COSMETIC("HUD.Margin.L"), 0) : 0;
    const int rightMargin = useMargins ? CVarGetInteger(CVAR_COSMETIC("HUD.Margin.R"), 0) : 0;
    const auto marginForMode = [&](int mode) {
        if (mode == ANCHOR_RIGHT) {
            // The health meter uses the right margin even when its margin toggle is off.
            return id == HUD_LAYOUT_HEARTS ? CVarGetInteger(CVAR_COSMETIC("HUD.Margin.R"), 0) : rightMargin;
        }
        if (mode == ANCHOR_LEFT || (mode == ANCHOR_NONE && id == HUD_LAYOUT_MAGIC)) {
            return leftMargin;
        }
        return 0;
    };
    int verticalMargin = 0;
    if (useMargins && control.verticalMargin == VerticalMargin::Top) {
        verticalMargin = -CVarGetInteger(CVAR_COSMETIC("HUD.Margin.T"), 0);
    } else if (useMargins && control.verticalMargin == VerticalMargin::Bottom) {
        verticalMargin = CVarGetInteger(CVAR_COSMETIC("HUD.Margin.B"), 0);
    }

    switch (id) {
        case HUD_LAYOUT_HEARTS: {
            const float scale =
                storedMode == ORIGINAL_LOCATION
                    ? 0.7f
                    : std::clamp(CVarGetFloat(CVAR_COSMETIC("HUD.HeartsCount.Scale"), 0.7f), 0.25f, 4.0f);
            const float halfHeart = 8 * scale;
            const int hearts = std::clamp<int>(gSaveContext.healthCapacity / 16, 3, 20);
            const int lineLength = CVarGetInteger(CVAR_COSMETIC("HUD.Hearts.LineLength"), 10);
            const int columns = lineLength > 0 ? std::min(lineLength, hearts) : hearts;
            sample.x -= halfHeart;
            sample.y -= halfHeart;
            sample.width = (columns - 1) * 10 + 2 * halfHeart;
            sample.height = ((hearts - 1) / columns) * 10 + 2 * halfHeart;
            positionOffsetX = 100 - halfHeart;
            positionOffsetY = 26 + static_cast<int>(scale * 15) - halfHeart;
            break;
        }
        case HUD_LAYOUT_MAGIC: {
            const int lineLength = CVarGetInteger(CVAR_COSMETIC("HUD.Hearts.LineLength"), 10);
            const int extraRows = lineLength > 0 ? std::max(0, (gSaveContext.healthCapacity - 1) / 16 / lineLength) : 0;
            const int rowDrop = R_MAGIC_BAR_LARGE_Y - R_MAGIC_BAR_SMALL_Y + 2;
            sample.x = R_MAGIC_BAR_X;
            sample.y = extraRows > 0 ? R_MAGIC_BAR_LARGE_Y + (extraRows - 1) * rowDrop : R_MAGIC_BAR_SMALL_Y;
            sample.width = 16 + MagicMeter_BarWidth(std::max<int>(48, gSaveContext.magicCapacity));
            if (storedMode == ANCHOR_TO_LIFE_METER) {
                positionOffsetX = getHealthMeterXOffset() + R_MAGIC_BAR_X - 1;
                positionOffsetY = getHealthMeterYOffset() + R_MAGIC_BAR_SMALL_Y - 2 + extraRows * rowDrop;
                verticalMargin = 0;
            }
            break;
        }
        case HUD_LAYOUT_A:
            sample.x = R_A_BTN_X + 8;
            sample.y = R_A_BTN_Y + 8;
            positionOffsetX = 8;
            positionOffsetY = 8;
            break;
        case HUD_LAYOUT_B:
            sample.x = R_ITEM_BTN_X(0);
            sample.y = R_ITEM_BTN_Y(0);
            break;
        case HUD_LAYOUT_DPAD:
            positionOffsetX = -8;
            positionOffsetY = -8;
            break;
        case HUD_LAYOUT_START: {
            const float scale = std::clamp(CVarGetFloat(CVAR_COSMETIC("HUD.StartButton.Scale"), 0.75f), 0.25f, 4.0f);
            sample.x = gSaveContext.language == LANGUAGE_FRA || gSaveContext.language == LANGUAGE_GER ? 130 : 132;
            if (storedMode != ORIGINAL_LOCATION) {
                sample.width = sample.height = static_cast<int>(32 * scale);
            }
            positionOffsetX = storedMode == ANCHOR_NONE ? 0 : -scale * 13;
            positionOffsetY = -scale * 13;
            break;
        }
        case HUD_LAYOUT_MINIMAP: {
            if (gPlayState->sceneNum >= SCENE_DEKU_TREE && gPlayState->sceneNum <= SCENE_ICE_CAVERN) {
                sample.x = R_DGN_MINIMAP_X;
                sample.y = R_DGN_MINIMAP_Y;
            } else if (gMapData && gPlayState->sceneNum >= SCENE_HYRULE_FIELD &&
                       gPlayState->sceneNum <= SCENE_OUTSIDE_GANONS_CASTLE) {
                const int mapIndex = gPlayState->sceneNum - SCENE_HYRULE_FIELD;
                sample = { static_cast<float>(R_OW_MINIMAP_X), static_cast<float>(R_OW_MINIMAP_Y),
                           static_cast<float>(gMapData->owMinimapWidth[mapIndex]),
                           static_cast<float>(gMapData->owMinimapHeight[mapIndex]) };
            }
            positionOffsetX = storedMode == ANCHOR_NONE ? 0 : sample.x;
            positionOffsetY = sample.y;
            break;
        }
        case HUD_LAYOUT_KEYS:
            if (CVarGetInteger(DUNGEON_KEY_HUD_STRIP_CVAR, 0)) {
                defaultMode = CVarGetInteger(DUNGEON_KEY_HUD_RIGHT_CVAR, 0) ? ANCHOR_RIGHT : ANCHOR_LEFT;
                sample.x = defaultMode == ANCHOR_RIGHT ? 320 - DUNGEON_KEY_STRIP_WIDTH : 0;
                sample.y = DUNGEON_KEY_STRIP_DEFAULT_TOP;
                sample.width = DUNGEON_KEY_STRIP_WIDTH;
                positionOffsetX = -DUNGEON_KEY_STRIP_ICON_OFFSET;
                keepVanillaMargins = false;
            }
            break;
        case HUD_LAYOUT_TIMER:
            sample.y = gSaveContext.healthCapacity > 0xA0 ? 54 : 46;
            positionOffsetX = storedMode == ANCHOR_NONE ? 204 : 0;
            break;
        case HUD_LAYOUT_MINIGAME:
            sample.x = WREG(32) + 28;
            sample.y = ZREG(15) - 2;
            positionOffsetX = 28 + (storedMode == ANCHOR_NONE ? 204 : 0);
            positionOffsetY = -2;
            break;
        case HUD_LAYOUT_CARROTS:
            sample.x = ZREG(14);
            sample.y = ZREG(15);
            break;
        case HUD_LAYOUT_GAMEPLAY_TIMER:
            positionOffsetX = storedMode == ANCHOR_NONE ? 203 : -1;
            positionOffsetY = -1;
            break;
        case HUD_LAYOUT_MAP_TITLE:
        case HUD_LAYOUT_BOSS_TITLE:
            // The title position controls use its center, with one extra pixel in the source width.
            positionOffsetX = -(live ? live->width + 1 : sample.width) / 2;
            positionOffsetY = -(live ? live->height : sample.height) / 2;
            if (storedMode == ANCHOR_LEFT) {
                // Unlike other elements, left-anchored title cards subtract their margin and 11 px.
                positionOffsetX -= 2 * leftMargin + 11;
            }
            break;
        default:
            break;
    }

    const int mode = storedMode == ORIGINAL_LOCATION ? defaultMode : storedMode;
    const float offsetX = OotHudEdge(mode) + marginForMode(mode) + positionOffsetX;
    const float offsetY = verticalMargin + positionOffsetY;
    int x = storedX;
    int y = storedY;
    if (storedMode == ORIGINAL_LOCATION) {
        sample.x += OotHudEdge(defaultMode) + (keepVanillaMargins ? marginForMode(defaultMode) : 0);
        sample.y += keepVanillaMargins ? verticalMargin : 0;
        // Seed the slider coordinates from the live rectangle before changing its mode.
        const Rect& origin = live ? *live : sample;
        x = std::lround(origin.x - offsetX);
        y = std::lround(origin.y - offsetY);
    } else {
        sample.x = storedX + offsetX;
        sample.y = storedY + offsetY;
    }

    return Element{ control.name,
                    live ? *live : sample,
                    { control.xCvar, control.yCvar, control.modeCvar, x, y, mode } };
}

Editor& GetOotHudLayoutEditor() {
    static Editor editor{ DescribeOotHud,
                          CanEditOotHudLayout,
                          [] { return Seasons_HasRod() ? static_cast<int>(Seasons_GetSeason()) : -1; },
                          0,
                          CVAR_SETTING("Notifications.Position"),
                          CVAR_SETTING("Notifications.Size") };
    return editor;
}
} // namespace

extern "C" bool OotHudLayout_IsEditing(void) {
    return GetOotHudLayoutEditor().IsEditing();
}

extern "C" void OotHudLayout_BeginFrame(void) {
    GetOotHudLayoutEditor().BeginFrame();
}

extern "C" void OotHudLayout_Record(HudLayoutId id, float x, float y, float width, float height) {
    auto& editor = GetOotHudLayoutEditor();
    if (editor.IsEditing() && !UiVisibility_IsHidden()) {
        editor.Record(id, { x, y, width, height });
    }
}
