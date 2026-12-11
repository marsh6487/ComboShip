#pragma once

#include "PickupCounterDraw.h"
#include <array>

namespace CurrentSeasonHud {
struct Style {
    const char* name;
    PickupCounter::Palette accent;
};

inline constexpr std::array kStyles{
    Style{ "Spring", { 243, 164, 194 } },
    Style{ "Summer", { 255, 210, 115 } },
    Style{ "Autumn", { 246, 147, 87 } },
    Style{ "Winter", { 168, 226, 252 } },
};
inline constexpr float kWidth = 118.0f;
inline constexpr float kHeight = 34.0f;
inline constexpr float kEntranceSeconds = 0.38f;

inline bool HasEmblem(int season) {
    return season >= 0 && season < static_cast<int>(kStyles.size());
}

inline void DrawEmblem(ImDrawList* draw, ImVec2 center, float scale, int season, float phase, ImU32 ink, ImU32 light) {
    constexpr float turn = 6.283185307f;
    const float wave = std::sin(turn * phase);
    const auto point = [=](float x, float y) { return ImVec2(center.x + x * scale, center.y + y * scale); };
    switch (season) {
        case 0: { // Blossom with five gently opening petals.
            for (int i = 0; i < 5; ++i) {
                const float angle = turn * i / 5 - turn / 4 + wave * 0.18f;
                const float reach = 4.6f + wave * 0.6f;
                draw->AddEllipseFilled(point(std::cos(angle) * reach, std::sin(angle) * reach),
                                       ImVec2(4.0f * scale, 2.6f * scale), ink, angle, 12);
            }
            draw->AddCircleFilled(center, 2.2f * scale, light, 10);
            break;
        }
        case 1: { // Sun with breathing rays.
            draw->AddCircleFilled(center, 4.2f * scale, ink, 20);
            draw->AddCircleFilled(point(-1.0f, -1.2f), 1.6f * scale, light, 10);
            for (int i = 0; i < 8; ++i) {
                const float angle = turn * i / 8 + phase * turn / 8;
                const float x = std::cos(angle), y = std::sin(angle);
                const float length = 9.4f + 1.1f * wave;
                draw->AddLine(point(6.1f * x, 6.1f * y), point(length * x, length * y), light, 1.3f * scale);
            }
            break;
        }
        case 2: { // Leaf rocking on its stem.
            const float angle = -0.78f + wave * 0.39f;
            const float c = std::cos(angle), s = std::sin(angle);
            const auto leaf = [&](float along, float across) {
                return point(c * along - s * across, s * along + c * across);
            };
            const ImVec2 outline[] = { leaf(10, 0), leaf(5, 4),   leaf(0, 5),  leaf(-4, 3),
                                       leaf(-6, 0), leaf(-4, -3), leaf(0, -5), leaf(5, -4) };
            draw->AddConvexPolyFilled(outline, IM_ARRAYSIZE(outline), ink);
            draw->AddLine(leaf(-9, 0), leaf(6, 0), light, 1.15f * scale);
            draw->AddLine(leaf(-2, 0), leaf(1, -3), light, 0.7f * scale);
            break;
        }
        case 3: { // Ice crystal that slowly turns.
            for (int i = 0; i < 6; ++i) {
                const float angle = turn * (i + phase) / 6;
                const float x = std::cos(angle), y = std::sin(angle);
                const auto branch = [&](float along, float across) {
                    return point(x * along - y * across, y * along + x * across);
                };
                draw->AddLine(center, branch(9, 0), ink, 1.2f * scale);
                draw->AddLine(branch(6.5f, 0), branch(4.5f, -2.5f), ink, scale);
                draw->AddLine(branch(6.5f, 0), branch(4.5f, 2.5f), ink, scale);
            }
            draw->AddCircleFilled(center, 1.7f * scale, light, 10);
            break;
        }
    }
}

inline void DrawBadge(ImDrawList* draw, ImVec2 topLeft, float scale, int season, double seconds) {
    if (!HasEmblem(season)) {
        return;
    }

    const Style& style = kStyles[season];
    const float appear = PickupCounter::Smooth(static_cast<float>(seconds) / kEntranceSeconds);
    const float phase = static_cast<float>(std::fmod(seconds, 6.0) / 6.0);
    const auto p = [&](float x, float y) {
        return ImVec2(topLeft.x + x * scale, topLeft.y + (y - 4.0f * (1.0f - appear)) * scale);
    };
    const auto ink = [&](float alpha) { return PickupCounter::Ink(style.accent, alpha * appear); };
    const ImU32 light = PickupCounter::Ink(255, 244, 219, appear);
    draw->AddRectFilled(p(1, 2), p(kWidth + 1, kHeight + 2), PickupCounter::Ink(3, 8, 15, appear * 0.55f), 8 * scale);
    draw->AddRectFilled(p(0, 0), p(kWidth, kHeight), PickupCounter::Ink(17, 24, 34, appear * 0.92f), 8 * scale);
    draw->AddRect(p(0, 0), p(kWidth, kHeight), ink(0.61f), 8 * scale, 0, scale);
    draw->AddCircleFilled(p(20, 17), 12.2f * scale, ink(0.12f), 24);
    DrawEmblem(draw, p(20, 17), scale, season, phase, ink(1.0f), light);

    constexpr float fontSize = 16.0f;
    const ImU32 lettering = PickupCounter::Ink(253, 249, 237, appear);
    draw->AddText(ImGui::GetFont(), fontSize * scale, p(39, (kHeight - fontSize) / 2), lettering, style.name);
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
