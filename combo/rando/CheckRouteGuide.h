#pragma once

namespace ComboRando::CheckRouteGuide {
inline constexpr char ShowCVar[] = "gTrackers.CheckTracker.ShowWhereToGo";
inline constexpr char UnvisitedCVar[] = "gTrackers.CheckTracker.WhereToGoUnvisitedEntrances";

inline constexpr char ShowLabel[] = "Where to Go";
inline constexpr char ShowHelp[] =
    "Show directions and available requirements for reachable checks using your current inventory.";
inline constexpr char UnvisitedLabel[] = "Reveal Unvisited Entrance Routes";
inline constexpr char UnvisitedHelp[] =
    "Show reachable routes through doors you have yet to visit. This reveals shuffled entrance destinations.";
} // namespace ComboRando::CheckRouteGuide
