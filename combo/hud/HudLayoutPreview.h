#pragma once

#include "DungeonKeyHud.h"
#include "HudLayoutGeometry.h"
#include "HudLayoutNative.h"
#include <imgui.h>
#include <libultraship/bridge/consolevariablebridge.h>

namespace Combo::HudLayout {

inline void DrawPreview(ImDrawList& draw, HudLayoutId id, const Rect& box) {
    constexpr ImU32 light = IM_COL32(242, 250, 255, 230);
    constexpr ImU32 dark = IM_COL32(16, 21, 29, 212);
    constexpr ImU32 gold = IM_COL32(248, 219, 118, 230);
    constexpr ImU32 green = IM_COL32(93, 235, 138, 228);
    const auto at = [&](float x, float y) { return ImVec2(box.x + box.width * x, box.y + box.height * y); };
    const auto text = [&](const char* value, float x, float width, ImU32 color) {
        auto* font = ImGui::GetFont();
        float size = std::min(box.height * 0.84f, 26.0f);
        auto extent = font->CalcTextSizeA(size, std::numeric_limits<float>::max(), 0, value);
        if (extent.x > box.width * width) {
            size *= box.width * width / extent.x;
            extent.x = box.width * width;
        }
        auto pos = at(x + width * 0.5f, 0.5f);
        pos.x -= extent.x * 0.5f;
        pos.y -= size * 0.5f;
        draw.AddText(font, size, pos, color, value);
    };

    switch (id) {
        case HUD_LAYOUT_HEARTS: {
            const float height = std::min(box.height, box.width / 3.0f);
            const int count = static_cast<int>(std::clamp(box.width / height, 3.0f, 10.0f));
            for (int i = 0; i < count; ++i) {
                const float x = box.x + height * i;
                const float y = box.y + (box.height - height) * 0.5f;
                constexpr ImU32 red = IM_COL32(244, 76, 101, 230);
                draw.AddCircleFilled({ x + height * 0.29f, y + height * 0.35f }, height * 0.22f, red);
                draw.AddCircleFilled({ x + height * 0.64f, y + height * 0.35f }, height * 0.22f, red);
                draw.AddTriangleFilled({ x + height * 0.08f, y + height * 0.42f },
                                       { x + height * 0.86f, y + height * 0.42f },
                                       { x + height * 0.46f, y + height * 0.88f }, red);
            }
            break;
        }
        case HUD_LAYOUT_MAGIC:
        case HUD_LAYOUT_ENEMY_HEALTH:
            draw.AddRectFilled(at(0, 0), at(1, 1), dark, 2.0f);
            draw.AddRectFilled(at(0.02f, 0.18f), at(0.78f, 0.82f),
                               id == HUD_LAYOUT_MAGIC ? green : IM_COL32(237, 77, 85, 228), 2.0f);
            break;
        case HUD_LAYOUT_A:
        case HUD_LAYOUT_B:
        case HUD_LAYOUT_C_UP:
        case HUD_LAYOUT_C_LEFT:
        case HUD_LAYOUT_C_DOWN:
        case HUD_LAYOUT_C_RIGHT:
        case HUD_LAYOUT_START: {
            const ImU32 buttonColor = id == HUD_LAYOUT_A       ? IM_COL32(55, 142, 234, 230)
                                      : id == HUD_LAYOUT_B     ? IM_COL32(58, 166, 105, 230)
                                      : id == HUD_LAYOUT_START ? IM_COL32(212, 79, 61, 230)
                                                               : gold;
            draw.AddCircleFilled(at(0.5f, 0.5f), std::min(box.width, box.height) * 0.48f, buttonColor);
            if (id == HUD_LAYOUT_A || id == HUD_LAYOUT_B || id == HUD_LAYOUT_START) {
                text(id == HUD_LAYOUT_A ? "A" : id == HUD_LAYOUT_B ? "B" : "S", 0, 1, light);
                break;
            }
            const float dx = id == HUD_LAYOUT_C_LEFT ? -0.22f : id == HUD_LAYOUT_C_RIGHT ? 0.22f : 0.0f;
            const float dy = id == HUD_LAYOUT_C_UP ? -0.22f : id == HUD_LAYOUT_C_DOWN ? 0.22f : 0.0f;
            draw.AddTriangleFilled(at(0.5f + dx, 0.5f + dy), at(0.5f - dx - dy, 0.5f - dy + dx),
                                   at(0.5f - dx + dy, 0.5f - dy - dx), dark);
            break;
        }
        case HUD_LAYOUT_DPAD:
            draw.AddRectFilled(at(0.32f, 0.04f), at(0.68f, 0.96f), light, 2.0f);
            draw.AddRectFilled(at(0.04f, 0.32f), at(0.96f, 0.68f), light, 2.0f);
            draw.AddRectFilled(at(0.39f, 0.39f), at(0.61f, 0.61f), dark, 2.0f);
            break;
        case HUD_LAYOUT_MINIMAP: {
            constexpr ImU32 map = IM_COL32(98, 208, 225, 206);
            draw.AddRectFilled(at(0, 0), at(1, 1), dark, 3.0f);
            const ImVec2 route[] = { at(0.16f, 0.75f), at(0.16f, 0.36f), at(0.42f, 0.36f), at(0.42f, 0.55f),
                                     at(0.66f, 0.55f), at(0.66f, 0.21f), at(0.86f, 0.21f), at(0.86f, 0.75f),
                                     at(0.55f, 0.75f), at(0.55f, 0.64f), at(0.31f, 0.64f), at(0.31f, 0.75f) };
            draw.AddPolyline(route, IM_ARRAYSIZE(route), map, ImDrawFlags_Closed, 2.0f);
            draw.AddTriangleFilled(at(0.74f, 0.4f), at(0.71f, 0.5f), at(0.79f, 0.47f), gold);
            break;
        }
        case HUD_LAYOUT_KEYS: {
            const bool strip = CVarGetInteger(DUNGEON_KEY_HUD_STRIP_CVAR, 0) != 0;
            if (strip) {
                draw.AddRectFilled(at(0, 0.06f), at(1, 0.94f), dark, 2.0f);
            }
            const float offset = strip ? 0.19f : 0.0f;
            const float radius = std::min(box.width, box.height) * 0.15f;
            draw.AddCircle(at(offset + 0.11f, 0.41f), radius, gold, 0, 2.0f);
            draw.AddLine(at(offset + 0.16f, 0.52f), at(offset + 0.33f, 0.76f), gold, 2.0f);
            draw.AddLine(at(offset + 0.29f, 0.7f), at(offset + 0.32f, 0.55f), gold, 2.0f);
            text("2", offset + 0.34f, 0.31f, light);
            break;
        }
        case HUD_LAYOUT_RUPEES:
            draw.AddQuadFilled(at(0.16f, 0.1f), at(0.29f, 0.48f), at(0.16f, 0.9f), at(0.03f, 0.48f), green);
            text("128", 0.3f, 0.7f, light);
            break;
        default: {
            const char* sample = "";
            switch (id) {
                case HUD_LAYOUT_TIMER:
                    sample = "01:24";
                    break;
                case HUD_LAYOUT_HAZARD_TIMER:
                    sample = "00:45";
                    break;
                case HUD_LAYOUT_MINIGAME:
                    sample = "Score 25";
                    break;
                case HUD_LAYOUT_CARROTS:
                    sample = "Carrots 6";
                    break;
                case HUD_LAYOUT_CLOCK:
                    sample = "Day 2";
                    break;
                case HUD_LAYOUT_SKULLTULAS:
                    sample = "x 12";
                    break;
                case HUD_LAYOUT_STONE_OF_AGONY:
                    sample = "!";
                    break;
                case HUD_LAYOUT_GAMEPLAY_TIMER:
                    sample = "01:24:30";
                    break;
                case HUD_LAYOUT_MAP_TITLE:
                    sample = "Area name";
                    break;
                case HUD_LAYOUT_BOSS_TITLE:
                    sample = "Boss name";
                    break;
                default:
                    break;
            }
            draw.AddRectFilled(at(0, 0), at(1, 1), dark, 2.0f);
            text(sample, 0, 1, id == HUD_LAYOUT_HAZARD_TIMER ? gold : light);
            break;
        }
    }
}

} // namespace Combo::HudLayout
