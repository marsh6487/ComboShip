#pragma once

#include "HudLayoutGeometry.h"
#include <array>
#include <cstdint>

namespace CurrentSeasonHud {
inline constexpr char kEnabledCvar[] = "gEnhancements.Graphics.CurrentSeasonHud";
inline constexpr char kShowNameCvar[] = "gEnhancements.Graphics.CurrentSeasonHudShowName";
inline constexpr char kStyleCvar[] = "gEnhancements.Graphics.CurrentSeasonHudStyle";
inline constexpr char kTravelOffsetXCvar[] = "gEnhancements.Graphics.CurrentSeasonTravelCardOffsetX";
inline constexpr char kTravelOffsetYCvar[] = "gEnhancements.Graphics.CurrentSeasonTravelCardOffsetY";
inline constexpr char kStyleLabel[] = "Weather Card Style";
inline constexpr char kStyleTooltip[] =
    "Persistent Animation stays in its usual HUD position. Travel Card slides across the screen on scene, room, "
    "or season changes, then leaves. Each has its own saved position. Both remain visible in True Hidden UI.";
inline constexpr std::array<const char*, 2> kStyleNames{ "Persistent Animation", "Travel Card" };
enum class Style { Persistent, Travel };
inline constexpr Style ReadStyle(int setting) {
    return setting == static_cast<int>(Style::Travel) ? Style::Travel : Style::Persistent;
}
inline constexpr char kOffsetXCvar[] = "gEnhancements.Graphics.CurrentSeasonHudOffsetX";
inline constexpr char kOffsetYCvar[] = "gEnhancements.Graphics.CurrentSeasonHudOffsetY";
inline constexpr char kLabel[] = "Current Season Graphic";
inline constexpr char kTooltip[] = "Show the active Rod of Seasons weather animation or travel card. Remains visible "
                                   "in True Hidden UI. Adjust its position in the HUD "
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

// Keep text-only mode exactly as before; Travel Card changes the graphic's presentation.
inline constexpr Style EffectiveStyle(int setting, DisplayOptions display) {
    return display.showGraphic ? ReadStyle(setting) : Style::Persistent;
}
inline constexpr float kTravelWidth = 224.0f;
inline constexpr float kTravelHeight = 64.0f;
inline constexpr float kTravelEntry = 0.45f;
inline constexpr float kTravelHold = 1.10f;
inline constexpr float kTravelExit = 0.35f;
inline constexpr float kTravelDuration = kTravelEntry + kTravelHold + kTravelExit;

inline constexpr float Width(Style style) {
    return style == Style::Travel ? kTravelWidth : kBoundsWidth;
}
inline constexpr float Height(Style style, DisplayOptions display) {
    return style == Style::Travel ? kTravelHeight + (display.showName ? 22.0f : 0.0f) : display.Height();
}
inline constexpr const char* OffsetX(Style style) {
    return style == Style::Travel ? kTravelOffsetXCvar : kOffsetXCvar;
}
inline constexpr const char* OffsetY(Style style) {
    return style == Style::Travel ? kTravelOffsetYCvar : kOffsetYCvar;
}

// Native scene initialization also changes the serial for a reload of the same scene/room.
struct TravelKey {
    uint32_t sceneSerial;
    int scene;
    int room;
    int season;
    int saveSlot;
    constexpr bool operator==(const TravelKey& other) const {
        return sceneSerial == other.sceneSerial && scene == other.scene && room == other.room &&
               season == other.season && saveSlot == other.saveSlot;
    }
    constexpr bool operator!=(const TravelKey& other) const {
        return !(*this == other);
    }
};

class TravelAnimation {
  public:
    void Reset() {
        mKey.reset();
        mElapsed = 0.0;
        Suspend();
    }
    void Suspend() {
        mReady = false;
    }
    double Seconds(TravelKey key, double now) {
        if (!std::isfinite(now)) {
            Suspend();
            return mElapsed;
        }
        if (!mKey || *mKey != key || now < mLast) {
            mKey = key;
            mElapsed = 0.0;
        } else if (mReady) {
            mElapsed = std::min<double>(kTravelDuration, mElapsed + now - mLast);
        }
        mLast = now;
        mReady = true;
        return mElapsed;
    }

  private:
    std::optional<TravelKey> mKey;
    double mElapsed = 0.0;
    double mLast = 0.0;
    bool mReady = false;
};

struct Placement {
    Combo::HudLayout::Rect bounds;
    int offsetX;
    int offsetY;
};

inline std::optional<Placement> Place(float imageHeight, const Combo::HudLayout::Rect& clip, int offsetX, int offsetY,
                                      DisplayOptions display, Style style = Style::Persistent) {
    using Combo::HudLayout::ClampDrag;
    using Combo::HudLayout::PositionValue;
    if (!display.IsVisible() || !clip.IsValid() || clip.width < 1.0f || clip.height < 1.0f ||
        !std::isfinite(imageHeight) || imageHeight < 1.0f) {
        return std::nullopt;
    }
    constexpr float inset = 16.0f;
    const bool travel = style == Style::Travel;
    // Leave ordinary hearts unobstructed, even when the user toggles True Hidden UI.
    const float topInset = travel ? 68.0f : inset;
    const float scale = std::min({ imageHeight / 720.0f, clip.width / (Width(style) + 2.0f * inset),
                                   clip.height / (Height(style, kGraphicAndName) + topInset + inset) });
    const float width = Width(style) * scale;
    const float height = Height(style, display) * scale;
    const float x = travel ? clip.x + inset * scale : clip.Right() - inset * scale - width;
    const float y = travel ? clip.y + topInset * scale : clip.Bottom() - inset * scale - height;
    const float dx = ClampDrag(offsetX * scale, x, width, clip.x, clip.Right());
    const float dy = ClampDrag(offsetY * scale, y, height, clip.y, clip.Bottom());
    return Placement{ { x + dx, y + dy, width, height },
                      PositionValue(0, dx, 1.0f / scale),
                      PositionValue(0, dy, 1.0f / scale) };
}
// Interpolate against the actual clipped game image, not the desktop or its letterbox bars.
inline std::optional<Combo::HudLayout::Rect> TravelSlide(const Combo::HudLayout::Rect& settled,
                                                         const Combo::HudLayout::Rect& clip, double seconds) {
    if (!std::isfinite(seconds) || seconds < 0.0 || seconds >= kTravelDuration || !settled.IsValid() ||
        !clip.IsValid()) {
        return std::nullopt;
    }
    const auto eased = [](double t) { return t * t * (3.0 - 2.0 * t); };
    auto moving = settled;
    if (seconds < kTravelEntry) {
        moving.x = static_cast<float>(clip.Right() + (settled.x - clip.Right()) * eased(seconds / kTravelEntry));
    } else if (seconds >= kTravelEntry + kTravelHold) {
        const double amount = (seconds - (kTravelEntry + kTravelHold)) / kTravelExit;
        moving.x =
            static_cast<float>(settled.x + (clip.x - settled.width - settled.x) * eased(std::clamp(amount, 0.0, 1.0)));
    }
    return moving;
}
} // namespace CurrentSeasonHud
