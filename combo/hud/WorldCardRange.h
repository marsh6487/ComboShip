#pragma once

#include <algorithm>
#include <cmath>

namespace WorldHud {

struct CardRange {
    float radius;
    float fullOpacityDistance;

    constexpr bool Contains(float distanceSquared) const {
        return distanceSquared < radius * radius;
    }

    float Opacity(float distanceSquared) const {
        return std::clamp((radius - std::sqrt(distanceSquared)) / (radius - fullOpacityDistance), 0.f, 1.f);
    }
};

inline constexpr CardRange kShuffledCardRange{ 450.f, 277.5f };
inline constexpr CardRange kGibdoRequestCardRange{ 360.f, 225.f };

} // namespace WorldHud
