#pragma once

#include "CurrentSeasonHud.h"
#include "CurrentSeasonHudTravelDraw.h"
#include "PickupCounterDraw.h"

namespace CurrentSeasonHud {
struct FrameUv {
    ImVec2 min;
    ImVec2 max;
};

inline FrameUv WeatherFrame(double seconds) {
    constexpr int frameCount = kColumns * kRows;
    constexpr double duration = static_cast<double>(frameCount) / kFramesPerSecond;
    const auto frame =
        std::min(frameCount - 1, static_cast<int>(std::fmod(std::max(0.0, seconds), duration) * kFramesPerSecond));
    const float x = (frame % kColumns) * kFrameSize;
    const float y = (frame / kColumns) * kFrameSize;
    // Sample within each cell so linear filtering cannot pull in an adjacent frame.
    return { { (x + 0.5f) / kAtlasWidth, (y + 0.5f) / kAtlasHeight },
             { (x + kFrameSize - 0.5f) / kAtlasWidth, (y + kFrameSize - 0.5f) / kAtlasHeight } };
}

inline void DrawInBounds(ImDrawList* draw, const Combo::HudLayout::Rect& bounds, int season, double seconds,
                         DisplayOptions display, ImTextureID texture) {
    if (!HasGraphic(season)) {
        return;
    }

    const float scale = bounds.width / kBoundsWidth;
    const float appear = PickupCounter::Smooth(static_cast<float>(seconds) / kEntranceSeconds);
    const float graphicLeft = bounds.x + 2.0f * scale;
    const float graphicTop = bounds.y + 2.0f * scale;
    if (display.showGraphic && texture) {
        const auto uv = WeatherFrame(seconds);
        draw->AddImage(texture, { graphicLeft, graphicTop },
                       { graphicLeft + kFrameSize * scale, graphicTop + kFrameSize * scale }, uv.min, uv.max,
                       PickupCounter::Ink(255, 255, 255, appear));
    }

    if (display.showName) {
        const char* name = kSeasons[season].name;
        auto* font = ImGui::GetFont();
        const float nominalSize = 16.0f * scale;
        const float nominalWidth = font->CalcTextSizeA(nominalSize, FLT_MAX, 0.0f, name).x;
        const float graphicWidth = kFrameSize * scale;
        const float width = std::min(nominalWidth, graphicWidth);
        const float size = nominalSize * graphicWidth / std::max(nominalWidth, graphicWidth);
        const float x = bounds.x + (bounds.width - width) * 0.5f;
        const float y = graphicTop + (display.showGraphic ? (kFrameSize + 1.0f) * scale : 0.0f);
        draw->AddText(font, size, { x + scale, y + scale }, PickupCounter::Ink(10, 18, 29, appear * 0.9f), name);
        draw->AddText(font, size, { x, y }, PickupCounter::Ink(255, 249, 235, appear), name);
    }
}

struct Animation {
    void Reset() {
        mSeason = -1;
    }

    double Seconds(int season, int saveSlot, double now) {
        if (mSeason != season || mSaveSlot != saveSlot || now < mStarted) {
            mSeason = season;
            mSaveSlot = saveSlot;
            mStarted = now;
        }
        return now - mStarted;
    }

  private:
    int mSeason = -1;
    int mSaveSlot = -1;
    double mStarted = 0.0;
};
} // namespace CurrentSeasonHud
