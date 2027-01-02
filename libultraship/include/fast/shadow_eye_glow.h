#pragma once

#include <chrono>

namespace Fast {
inline float GetShadowEyeGlowPhase() {
    using namespace std::chrono;
    // One six-second loop on every renderer, independent of interpolation FPS.
    constexpr milliseconds period(6000);
    const auto elapsed = duration_cast<milliseconds>(steady_clock::now().time_since_epoch());
    return static_cast<float>((elapsed % period).count()) / period.count();
}
} // namespace Fast
