#pragma once

#include "combo/rando/ContainerTintColors.h"
#include <imgui.h>
#include <ship/Context.h>
#include <ship/window/Window.h>

namespace ComboRando::ContainerColorsMenu {
inline void Draw(ContainerTintColors::Category lastCategory) {
    const bool expanded = ImGui::TreeNode("Container Colors");
    ImGui::SetItemTooltip("Adjust the colors on cow rings, beehives, and Gold Skulltulas. "
                          "In Majora's Mask, the colors also apply to snowballs and trees.");
    if (!expanded) {
        return;
    }

    const auto last = static_cast<unsigned>(lastCategory);
    bool changed = false;
    for (unsigned index = 1; index <= last; ++index) {
        const auto& setting = ContainerTintColors::Settings[index];
        const auto color = ContainerTintColors::PackedColor(static_cast<ContainerTintColors::Category>(index));
        float rgb[] = { ((color >> 16) & 0xFF) / 255.0f, ((color >> 8) & 0xFF) / 255.0f, (color & 0xFF) / 255.0f };
        if (ImGui::ColorEdit3(setting.label, rgb, ImGuiColorEditFlags_NoInputs)) {
            const int red = static_cast<int>(rgb[0] * 255.0f + 0.5f);
            const int green = static_cast<int>(rgb[1] * 255.0f + 0.5f);
            const int blue = static_cast<int>(rgb[2] * 255.0f + 0.5f);
            CVarSetInteger(setting.name, (red << 16) | (green << 8) | blue);
            changed = true;
        }
    }
    if (ImGui::SmallButton("Reset colors")) {
        for (unsigned index = 1; index <= last; ++index) {
            CVarClear(ContainerTintColors::Settings[index].name);
        }
        changed = true;
    }
    if (changed) {
        Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
    }
    ImGui::TreePop();
}
} // namespace ComboRando::ContainerColorsMenu
