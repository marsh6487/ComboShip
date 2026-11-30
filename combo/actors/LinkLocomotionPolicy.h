#pragma once

#include <string>
#include <string_view>

namespace LinkLocomotion {
constexpr int Frames(bool run) {
    return run ? 20 : 29;
}

inline bool IsFreeCycle(std::string_view path, bool run) {
    if (path.starts_with("__OTR__"))
        path.remove_prefix(7);
    if (path.starts_with("alt/"))
        path.remove_prefix(4);
    return path == (run ? "objects/gameplay_keep/gPlayerAnim_link_normal_run_free"
                        : "objects/gameplay_keep/gPlayerAnim_link_normal_walk_free");
}

inline std::string ClipPath(bool adult, bool run, const char* outfit) {
    const char* clip = run ? "FreeRun" : "FreeWalk";
    if (outfit != nullptr) {
        std::string_view skeleton(outfit);
        if (skeleton.starts_with("__OTR__"))
            skeleton.remove_prefix(7);
        const auto end = skeleton.rfind('/');
        if (end != std::string_view::npos)
            return std::string(skeleton.substr(0, end)) + "/Animations/" + clip;
        return {};
    }
    return std::string(adult ? "custom/link_locomotion/adult/" : "custom/link_locomotion/child/") + clip;
}
} // namespace LinkLocomotion
