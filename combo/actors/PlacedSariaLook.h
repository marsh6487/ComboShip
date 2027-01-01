#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace PlacedSariaLook {
// MM and OoT angle units: 0x4000 = 90 degrees.
constexpr float kNoticeRadius = 180.0f;
constexpr float kNoticeHeight = 100.0f;
constexpr int kAttentionYaw = 0x6AAA; // 150 degrees; never twist through the rear seam.
constexpr int kMaxYaw = 0x2400;       // ~51 degrees.
constexpr int kMaxPitch = 0x1200;     // ~25 degrees.
constexpr int kMaxStep = 0x0400;

struct Angles {
    int16_t yaw = 0;
    int16_t pitch = 0;
};

inline int16_t RelativeYaw(int16_t towards, int16_t facing) {
    int delta = int(towards) - int(facing);
    if (delta > 32767)
        delta -= 65536;
    else if (delta < -32768)
        delta += 65536;
    return static_cast<int16_t>(delta);
}

inline bool Notices(float distance, float height, int16_t yaw) {
    return std::isfinite(distance) && std::isfinite(height) && distance >= 1.0f && distance <= kNoticeRadius &&
           std::abs(height) <= kNoticeHeight && std::abs(int(yaw)) <= kAttentionYaw;
}

inline Angles Target(int16_t yaw, int16_t pitch) {
    return { static_cast<int16_t>(std::clamp(int(yaw), -kMaxYaw, kMaxYaw)),
             static_cast<int16_t>(std::clamp(int(pitch), -kMaxPitch, kMaxPitch)) };
}

inline int16_t Approach(int16_t current, int16_t target) {
    const int delta = int(target) - int(current);
    if (std::abs(delta) <= 0x20)
        return target;
    const int step = std::clamp(delta / 5, -kMaxStep, kMaxStep);
    return static_cast<int16_t>(int(current) + step);
}

inline void Update(Angles& current, Angles target) {
    current.yaw = Approach(current.yaw, target.yaw);
    current.pitch = Approach(current.pitch, target.pitch);
}
} // namespace PlacedSariaLook
