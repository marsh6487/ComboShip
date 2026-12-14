#pragma once

#include "../gameplay/SwordBeamSetting.h"
#include "WhatsNew.h"
#include <imgui.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/window/Window.h>

namespace SwordBeamMenu {
inline void Draw() {
    constexpr const char* labels[] = { "Off", "Fierce Deity", "Shadow" };
    constexpr const char* tooltips[] = {
        "Disable the optional sword beam.",
        "Blue beam with pulsing blue particles. Costs no magic.",
        "Black and red beam with pulsing black and red particles. Costs no magic.",
    };
    int current = CVarGetInteger(SWORD_BEAM_CVAR, SWORD_BEAM_OFF);
    if (current < SWORD_BEAM_OFF || current > SWORD_BEAM_SHADOW) {
        current = SWORD_BEAM_OFF;
    }
    WhatsNew::Scope highlight(SWORD_BEAM_CVAR, SWORD_BEAM_LABEL, CVarGetInteger(WhatsNew::kEnabledCvar, 1) != 0);
    const bool open = ImGui::BeginCombo(SWORD_BEAM_LABEL, labels[current]);
    ImGui::SetItemTooltip("Lock on to a nearby enemy and slash with a regular sword to fire.");
    if (!open) {
        return;
    }
    for (int choice = SWORD_BEAM_OFF; choice <= SWORD_BEAM_SHADOW; ++choice) {
        if (ImGui::Selectable(labels[choice], choice == current)) {
            CVarSetInteger(SWORD_BEAM_CVAR, choice);
            Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        }
        ImGui::SetItemTooltip("%s", tooltips[choice]);
        if (choice == current) {
            ImGui::SetItemDefaultFocus();
        }
    }
    ImGui::EndCombo();
}
} // namespace SwordBeamMenu
