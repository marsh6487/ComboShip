#pragma once

namespace ComboRando::EntranceTrackerFilter {
enum class Category { None, Dungeon, Shop };

inline constexpr const char* Labels[] = { "All entrances", "Dungeon entrances", "Shops" };

constexpr bool Matches(Category filter, Category visibleSource, Category visibleDestination) {
    return filter == Category::None || filter == visibleSource || filter == visibleDestination;
}
} // namespace ComboRando::EntranceTrackerFilter
