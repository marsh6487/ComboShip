#pragma once

#include "CurrentSeasonHud.h"
#include <imgui.h>
#include <cfloat>
#include <initializer_list>

namespace CurrentSeasonHud {
// Original scalable enamel and botanical compass. No game sprite sheet is
// needed for the travel presentation. The existing animation remains separate.
struct TravelPalette {
    ImU32 dark;
    ImU32 enamel;
    ImU32 highlight;
    ImU32 accent;
    ImU32 rim;
};

inline constexpr std::array kTravelPalettes{
    TravelPalette{ IM_COL32(40, 47, 41, 255), IM_COL32(71, 105, 64, 255), IM_COL32(154, 201, 125, 255),
                   IM_COL32(251, 171, 196, 255), IM_COL32(231, 210, 159, 255) },
    TravelPalette{ IM_COL32(47, 53, 28, 255), IM_COL32(117, 126, 36, 255), IM_COL32(187, 204, 86, 255),
                   IM_COL32(255, 227, 112, 255), IM_COL32(244, 212, 128, 255) },
    TravelPalette{ IM_COL32(61, 36, 31, 255), IM_COL32(142, 68, 44, 255), IM_COL32(217, 139, 65, 255),
                   IM_COL32(255, 190, 107, 255), IM_COL32(234, 190, 127, 255) },
    TravelPalette{ IM_COL32(28, 49, 66, 255), IM_COL32(56, 106, 137, 255), IM_COL32(128, 197, 222, 255),
                   IM_COL32(208, 246, 255, 255), IM_COL32(218, 229, 230, 255) },
};

inline void DrawTravelInBounds(ImDrawList* draw, const Combo::HudLayout::Rect& bounds, int season, bool showName) {
    if (!draw || !HasGraphic(season) || !bounds.IsValid()) {
        return;
    }

    const auto& palette = kTravelPalettes[season];
    const float scale = bounds.width / kTravelWidth;
    const auto at = [&](float x, float y) { return ImVec2{ bounds.x + x * scale, bounds.y + y * scale }; };
    const auto poly = [&](std::initializer_list<ImVec2> coords, ImU32 col) {
        std::array<ImVec2, 16> pts;
        size_t i = 0;
        for (auto p : coords) {
            pts[i++] = at(p.x, p.y);
        }
        draw->AddConvexPolyFilled(pts.data(), static_cast<int>(i), col);
    };
    const auto line = [&](float ax, float ay, float bx, float by, ImU32 color, float weight = 1.0f) {
        draw->AddLine(at(ax, ay), at(bx, by), color, weight * scale);
    };
    const auto curve = [&](float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy, ImU32 color,
                           float weight) {
        draw->AddBezierCubic(at(ax, ay), at(bx, by), at(cx, cy), at(dx, dy), color, weight * scale);
    };
    const auto diamond = [&](float x, float y, float rx, float ry, ImU32 color) {
        poly({ { x, y - ry }, { x + rx, y }, { x, y + ry }, { x - rx, y } }, color);
    };
    const auto circle = [&](float x, float y, float radius, ImU32 color) {
        draw->AddCircleFilled(at(x, y), radius * scale, color);
    };

    // Raised cut-corner ribbon, inset enamel field, metallic rims and a subtle
    // bottom cast shadow. A solitary sunward compass interrupts the ribbon.
    poly({ { 6, 34 }, { 23, 16 }, { 201, 16 }, { 218, 34 }, { 201, 53 }, { 23, 53 } }, IM_COL32(12, 19, 27, 116));
    poly({ { 6, 31 }, { 23, 12 }, { 201, 12 }, { 218, 31 }, { 201, 50 }, { 23, 50 } }, palette.dark);
    poly({ { 9, 31 }, { 24, 14 }, { 200, 14 }, { 215, 31 }, { 200, 48 }, { 24, 48 } }, palette.rim);
    poly({ { 13, 31 }, { 26, 17 }, { 198, 17 }, { 211, 31 }, { 198, 45 }, { 26, 45 } }, palette.dark);
    poly({ { 16, 31 }, { 28, 19 }, { 196, 19 }, { 208, 31 }, { 196, 43 }, { 28, 43 } }, palette.enamel);
    draw->AddRectFilledMultiColor(at(29, 19), at(195, 31), palette.highlight, palette.highlight, palette.enamel,
                                  palette.enamel);
    draw->AddRectFilledMultiColor(at(29, 31), at(195, 43), palette.enamel, palette.enamel, palette.dark, palette.dark);
    line(30, 21, 194, 21, IM_COL32(255, 255, 255, 114));
    line(30, 42, 194, 42, IM_COL32(12, 18, 26, 90));
    for (float x : { 23.0f, 201.0f }) {
        diamond(x, 31, 6, 9, palette.rim);
        diamond(x, 31, 3.5f, 5.5f, palette.accent);
    }

    // Thin gold stems with paired tapered leaves follow the ribbon, not a
    // replicated game ornament. Accent tones match the center emblem.
    for (float sign : { -1.0f, 1.0f }) {
        const auto side = [&](float d) { return 112.0f + sign * d; };
        curve(side(22), 33, side(39), 39, side(50), 22, side(77), 30, palette.rim, 1.4f);
        for (float d : { 37.0f, 53.0f, 66.0f }) {
            const float x = side(d);
            const float rx = sign * 9.0f;
            const float y = d == 53.0f ? 30.0f : 32.0f;
            // Clockwise mirrored vertices for anti-aliased outward edges.
            if (sign > 0) {
                poly({ { x, y }, { x + rx * 0.2f, y - 6 }, { x + rx, y - 9 }, { x + rx * 0.7f, y - 2 } },
                     palette.accent);
                poly({ { x, y }, { x + rx * 0.7f, y + 2 }, { x + rx, y + 7 }, { x + rx * 0.2f, y + 5 } },
                     palette.accent);
            } else {
                poly({ { x, y }, { x + rx * 0.7f, y - 2 }, { x + rx, y - 9 }, { x + rx * 0.2f, y - 6 } },
                     palette.accent);
                poly({ { x, y }, { x + rx * 0.2f, y + 5 }, { x + rx, y + 7 }, { x + rx * 0.7f, y + 2 } },
                     palette.accent);
            }
        }
    }

    // Beveled compass medallion rather than a sprite reproduction.
    diamond(112, 34, 32, 29, IM_COL32(15, 21, 30, 150));
    diamond(112, 31, 31, 30, palette.dark);
    diamond(112, 31, 29, 28, palette.rim);
    diamond(112, 31, 25, 24, palette.dark);
    circle(112, 31, 22, palette.rim);
    circle(112, 31, 20, palette.enamel);
    draw->AddCircle(at(112, 31), 17.8f * scale, palette.highlight, 0, 0.8f * scale);
    for (int q = 0; q < 4; ++q) {
        const float a = q * 1.57079632679f;
        circle(112 + 19.5f * std::cos(a), 31 + 19.5f * std::sin(a), 1.15f, palette.accent);
    }
    // Distinct elements drawn at arbitrary display resolution with no atlas.
    if (season == 0) {
        // Five spring petals surrounding a golden center, with a hint of stem.
        for (int petal = 0; petal < 5; ++petal) {
            const float a = petal * 1.2566370614f - 1.57079632679f;
            circle(112 + 7.0f * std::cos(a), 30 + 7.0f * std::sin(a), 5.0f, palette.accent);
            circle(112 + 8.2f * std::cos(a), 28.5f + 8.2f * std::sin(a), 1.3f, IM_COL32(255, 230, 213, 220));
        }
        circle(112, 30, 4.2f, IM_COL32(246, 209, 116, 255));
        circle(111, 29, 1.2f, IM_COL32(255, 246, 204, 255));
        line(112, 34, 110, 43, palette.highlight, 1.8f);
        poly({ { 110, 42 }, { 103, 39 }, { 108, 38 } }, palette.highlight);
    } else if (season == 1) {
        for (int ray = 0; ray < 8; ++ray) {
            const float a = ray * 0.78539816339f;
            line(112 + 9.4f * std::cos(a), 31 + 9.4f * std::sin(a), 112 + 14.8f * std::cos(a), 31 + 14.8f * std::sin(a),
                 palette.accent, 2.0f);
        }
        circle(112, 31, 8, palette.accent);
        circle(110.5f, 29.5f, 5.5f, IM_COL32(255, 247, 173, 255));
    } else if (season == 2) {
        poly({ { 111, 19 }, { 124, 19 }, { 125, 31 }, { 118, 40 }, { 109, 42 }, { 101, 35 }, { 103, 26 } },
             palette.accent);
        poly({ { 111, 19 }, { 124, 19 }, { 109, 42 }, { 101, 35 }, { 103, 26 } }, palette.highlight);
        line(106, 44, 122, 22, palette.dark, 1.5f);
        line(111, 37, 103, 32, palette.dark);
        line(114, 32, 122, 32, palette.dark);
        line(117, 28, 109, 25, palette.dark);
    } else {
        for (int ray = 0; ray < 6; ++ray) {
            const float a = ray * 1.0471975512f;
            const float ux = std::cos(a), uy = std::sin(a);
            line(112, 31, 112 + 14.5f * ux, 31 + 14.5f * uy, palette.accent, 1.7f);
            for (float side : { -1.0f, 1.0f }) {
                line(112 + 9.0f * ux, 31 + 9.0f * uy, 112 + 12.1f * ux - 4.0f * side * uy,
                     31 + 12.1f * uy + 4.0f * side * ux, palette.accent, 1.4f);
            }
        }
        circle(112, 31, 2.9f, IM_COL32(236, 251, 255, 255));
    }

    if (showName) {
        const char* name = kSeasons[season].name;
        ImFont* font = ImGui::GetFont();
        const float size = 16.0f * scale;
        const float width = font->CalcTextSizeA(size, FLT_MAX, 0.0f, name).x;
        const float x = bounds.x + (bounds.width - width) * 0.5f;
        const float y = bounds.y + 65.0f * scale;
        draw->AddText(font, size, { x + scale, y + scale }, IM_COL32(10, 18, 29, 235), name);
        draw->AddText(font, size, { x, y }, IM_COL32(255, 250, 233, 255), name);
    }
}
} // namespace CurrentSeasonHud
