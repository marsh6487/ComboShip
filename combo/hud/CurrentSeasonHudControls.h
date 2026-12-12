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

    int x = CVarGetInteger(kOffsetXCvar, 0);
    int y = CVarGetInteger(kOffsetYCvar, 0);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
    if (ImGui::InputInt("X Offset", &x)) {
        CVarSetInteger(kOffsetXCvar, x);
        changed = true;
    }
    ImGui::SetItemTooltip("Negative values move left from the bottom-right anchor.");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
    if (ImGui::InputInt("Y Offset", &y)) {
        CVarSetInteger(kOffsetYCvar, y);
        changed = true;
    }
    ImGui::SetItemTooltip("Negative values move up from the bottom-right anchor.");
    if (ImGui::Button("Reset Position") && (x != 0 || y != 0)) {
        CVarSetInteger(kOffsetXCvar, 0);
        CVarSetInteger(kOffsetYCvar, 0);
        changed = true;
    }
    ImGui::PopID();
    return changed;
}
} // namespace CurrentSeasonHud
