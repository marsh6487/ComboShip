#pragma once

#include "HudLayoutGeometry.h"
#include <array>

namespace CurrentSeasonHud {
inline constexpr char kEnabledCvar[] = "gEnhancements.Graphics.CurrentSeasonHud";
inline constexpr char kShowNameCvar[] = "gEnhancements.Graphics.CurrentSeasonHudShowName";
inline constexpr char kOffsetXCvar[] = "gEnhancements.Graphics.CurrentSeasonHudOffsetX";
inline constexpr char kOffsetYCvar[] = "gEnhancements.Graphics.CurrentSeasonHudOffsetY";
inline constexpr char kLabel[] = "Current Season Graphic";
inline constexpr char kTooltip[] = "Show the active Rod of Seasons weather animation. Adjust its position in the HUD "
                                   "settings under Current Season Graphic.";
inline constexpr char kShowNameLabel[] = "Show Current Season Name";
inline constexpr char kShowNameTooltip[] = "Show the season name on the HUD, below the animation when both are on.";

struct SeasonArt {
    const char* name;
    const char* archivePath;
};
inline constexpr std::array kSeasons{
    SeasonArt{ "Spring", "gui/comboship/current_season/v1/spring.png" },
    SeasonArt{ "Summer", "gui/comboship/current_season/v1/summer.png" },
    SeasonArt{ "Autumn", "gui/comboship/current_season/v1/autumn.png" },
    SeasonArt{ "Winter", "gui/comboship/current_season/v1/winter.png" },
};

inline constexpr int kFrameSize = 64;
inline constexpr int kColumns = 10;
inline constexpr int kRows = 8;
inline constexpr int kFramesPerSecond = 20;
inline constexpr int kAtlasWidth = kFrameSize * kColumns;
inline constexpr int kAtlasHeight = kFrameSize * kRows;
inline constexpr float kBoundsWidth = kFrameSize + 4.0f;
inline constexpr float kEntranceSeconds = 0.38f;

inline constexpr bool HasGraphic(int season) {
    return season >= 0 && season < static_cast<int>(kSeasons.size());
}

struct DisplayOptions {
    bool showGraphic;
    bool showName;

    constexpr bool IsVisible() const {
        return showGraphic || showName;
    }

    constexpr float Height() const {
        return (showGraphic ? kFrameSize : 0) + (showName ? 22.0f : 4.0f);
    }
};

inline constexpr DisplayOptions kGraphicAndName{ true, true };

struct Placement {
    Combo::HudLayout::Rect bounds;
    int offsetX;
    int offsetY;
};

inline std::optional<Placement> Place(float imageHeight, const Combo::HudLayout::Rect& clip, int offsetX, int offsetY,
                                      DisplayOptions display) {
    using Combo::HudLayout::ClampDrag;
    using Combo::HudLayout::PositionValue;
    if (!display.IsVisible() || !clip.IsValid() || clip.width < 1.0f || clip.height < 1.0f ||
        !std::isfinite(imageHeight) || imageHeight < 1.0f) {
        return std::nullopt;
    }
    constexpr float inset = 16.0f;
    const float scale = std::min({ imageHeight / 720.0f, clip.width / (kBoundsWidth + 2.0f * inset),
                                   clip.height / (kGraphicAndName.Height() + 2.0f * inset) });
    const float width = kBoundsWidth * scale;
    const float height = display.Height() * scale;
    const float x = clip.Right() - inset * scale - width;
    const float y = clip.Bottom() - inset * scale - height;
    const float dx = ClampDrag(offsetX * scale, x, width, clip.x, clip.Right());
    const float dy = ClampDrag(offsetY * scale, y, height, clip.y, clip.Bottom());
    return Placement{ { x + dx, y + dy, width, height },
                      PositionValue(0, dx, 1.0f / scale),
                      PositionValue(0, dy, 1.0f / scale) };
}
} // namespace CurrentSeasonHud
