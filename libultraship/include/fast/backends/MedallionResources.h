#pragma once

#include "fast/MedallionField.h"
#include <chrono>

namespace Fast {
// All passes for a rendered frame share one timestamp. The noise counter
// wraps every 150 frames and would visibly reset the flowing materials.
inline float MedallionSeconds() {
    using Clock = std::chrono::steady_clock;
    static const auto epoch = Clock::now();
    return std::chrono::duration<float>(Clock::now() - epoch).count();
}
} // namespace Fast
