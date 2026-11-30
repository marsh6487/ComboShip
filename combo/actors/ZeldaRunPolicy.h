#pragma once
#include <string_view>
#include "LinkLocomotionPolicy.h"
#include "ZeldaRun.h"

namespace ZeldaRun {
enum Age { Child = ZELDA_RUN_CHILD, Adult = ZELDA_RUN_ADULT, Both = ZELDA_RUN_BOTH };
constexpr int kFrames = 20;
constexpr int kWordsPerFrame = 67;
inline bool AgeAllowed(int ages, bool adult) {
    return ages == Both || (ages == Adult && adult) || (ages == Child && !adult);
}
inline bool IsFreeRun(std::string_view path) {
    return LinkLocomotion::IsFreeCycle(path, true);
}
} // namespace ZeldaRun
