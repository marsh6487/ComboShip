#pragma once

#include "../gameplay/MedallionAppearance.h"
#include <imgui.h>
#include <stdint.h>

namespace MedallionAppearanceMenu {

inline void DrawUnavailable(const char* reason) {
    ImGui::TextUnformatted("Medallion Appearance");
    ImGui::TextDisabled("%s", reason);
}

inline void Draw(uint8_t& selected, uint8_t& flags, unsigned ownershipMask) {
    static const char* const labels[] = {
        "None", "Hydromancer", "Luminary", "Soulweaver", "Zephyr", "Nightstalker", "Pyreborn",
    };
    static const char* const lockedLabels[] = {
        "None",
        "Hydromancer (requires Water Medallion)",
        "Luminary (requires Light Medallion)",
        "Soulweaver (requires Spirit Medallion)",
        "Zephyr (requires Forest Medallion)",
        "Nightstalker (requires Shadow Medallion)",
        "Pyreborn (requires Fire Medallion)",
    };

    ImGui::PushID("MedallionAppearance");
    int current = MedallionAppearance_Resolve(selected, ownershipMask);
    if (ImGui::BeginCombo("Medallion Appearance", labels[current])) {
        for (int form = MEDALLION_APPEARANCE_NONE; form <= MEDALLION_APPEARANCE_FIRE; ++form) {
            const bool unlocked =
                form == MEDALLION_APPEARANCE_NONE || (ownershipMask & MedallionAppearance_MaskFor(form)) != 0;
            ImGui::PushID(form);
            ImGui::BeginDisabled(!unlocked);
            if (ImGui::Selectable(unlocked ? labels[form] : lockedLabels[form], current == form) && unlocked) {
                selected = static_cast<uint8_t>(form);
                current = form;
            }
            if (current == form)
                ImGui::SetItemDefaultFocus();
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("Choose a medallion appearance without its spell abilities or magic cost. "
                          "A medallion is required to unlock its form.");

    ImGui::BeginDisabled(current == MEDALLION_APPEARANCE_NONE);
    bool eyes = (flags & MEDALLION_COSMETIC_NO_EYE_FLAMES) == 0;
    if (ImGui::Checkbox("Animated eye flames", &eyes)) {
        if (eyes)
            flags &= ~MEDALLION_COSMETIC_NO_EYE_FLAMES;
        else
            flags |= MEDALLION_COSMETIC_NO_EYE_FLAMES;
    }
    ImGui::EndDisabled();

    ImGui::BeginDisabled(current != MEDALLION_APPEARANCE_WATER);
    bool footsteps = (flags & MEDALLION_COSMETIC_NO_FOOTSTEPS) == 0;
    if (ImGui::Checkbox("Hydromancer shallow-water footsteps", &footsteps)) {
        if (footsteps)
            flags &= ~MEDALLION_COSMETIC_NO_FOOTSTEPS;
        else
            flags |= MEDALLION_COSMETIC_NO_FOOTSTEPS;
    }
    ImGui::EndDisabled();

    ImGui::TextWrapped("Select or remove an owned appearance with A on the OoT Quest Status medallion. "
                       "Use an equipped medallion with alternative spells enabled to choose powers or appearance. "
                       "Water appearance retains water walking. Active spells take priority; "
                       "cosmetic selection resumes on exit. Saved with this file.");
    ImGui::PopID();
}

} // namespace MedallionAppearanceMenu
