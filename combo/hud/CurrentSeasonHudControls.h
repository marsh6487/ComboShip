#pragma once

#include "CurrentSeasonHud.h"
#include <imgui.h>
#include <libultraship/bridge/consolevariablebridge.h>

namespace CurrentSeasonHud {
inline bool DrawPlacementControls() {
    if (!ImGui::CollapsingHeader(kLabel)) {
        return false;
    }

    ImGui::PushID(kLabel);
    bool changed = false;
    bool showGraphic = CVarGetInteger(kEnabledCvar, 0) != 0;
    if (ImGui::Checkbox("Show Weather Animation", &showGraphic)) {
        CVarSetInteger(kEnabledCvar, showGraphic);
        changed = true;
    }
    bool showName = CVarGetInteger(kShowNameCvar, 0) != 0;
    if (ImGui::Checkbox(kShowNameLabel, &showName)) {
        CVarSetInteger(kShowNameCvar, showName);
        changed = true;
    }

    int presentation = static_cast<int>(ReadStyle(CVarGetInteger(kStyleCvar, 0)));
    const auto style = EffectiveStyle(presentation, { showGraphic || !showName, showName });
    const auto* xCvar = OffsetX(style);
    const auto* yCvar = OffsetY(style);
    int x = CVarGetInteger(xCvar, 0);
    int y = CVarGetInteger(yCvar, 0);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
    if (ImGui::InputInt("X Offset", &x)) {
        CVarSetInteger(xCvar, x);
        changed = true;
    }
    ImGui::SetItemTooltip(style == Style::Travel ? "Positive values move right from the upper-left anchor."
                                                 : "Negative values move left from the bottom-right anchor.");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
    if (ImGui::InputInt("Y Offset", &y)) {
        CVarSetInteger(yCvar, y);
        changed = true;
    }
    ImGui::SetItemTooltip(style == Style::Travel ? "Positive values move down from the upper-left anchor."
                                                 : "Negative values move up from the bottom-right anchor.");
    if (ImGui::Button("Reset Position") && (x != 0 || y != 0)) {
        CVarSetInteger(xCvar, 0);
        CVarSetInteger(yCvar, 0);
        changed = true;
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
    if (ImGui::Combo(kStyleLabel, &presentation, kStyleNames.data(), static_cast<int>(kStyleNames.size()))) {
        CVarSetInteger(kStyleCvar, presentation);
        changed = true;
    }
    ImGui::SetItemTooltip("%s", kStyleTooltip);
    ImGui::PopID();
    return changed;
}
} // namespace CurrentSeasonHud
