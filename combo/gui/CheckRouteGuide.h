#pragma once

#ifdef COMBO_BUILD
#include "combo/ComboResolve.h"
#include <imgui.h>
#include <cstdint>
#include <string>

namespace ComboRando::CheckRouteGuide {
inline std::string CrossGameDestinationName(int game, int32_t entrance) {
    using GetLabel = const char* (*)(int32_t);
    const bool toOot = game == 0;
    const auto getLabel = reinterpret_cast<GetLabel>(
        Combo_ResolveSym(toOot ? "soh" : "2ship",
                         toOot ? "SOH_GetEntranceTrackerDestinationLabel" : "MM_GetEntranceTrackerDestinationLabel"));
    const char* label = getLabel ? getLabel(entrance) : nullptr;
    return std::string(toOot ? "OoT" : "MM") + " - " + (label ? label : "Entrance " + std::to_string(entrance));
}

inline void DrawCrossGameEntrance(const std::string& source, int game, int32_t entrance, bool discovered) {
    const auto destination = CrossGameDestinationName(game, entrance);
    ImGui::TextWrapped("%s -> %s%s", source.c_str(), destination.c_str(), discovered ? "" : " (Unvisited)");
}
} // namespace ComboRando::CheckRouteGuide
#endif
