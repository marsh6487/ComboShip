#pragma once

#include <string>
#include <string_view>

namespace LinkLocomotion {
constexpr int Frames(bool run) {
    return run ? 20 : 29;
}

inline std::string_view CanonicalPath(std::string_view path) {
    if (path.starts_with("__OTR__"))
        path.remove_prefix(7);
    if (path.starts_with("alt/"))
        path.remove_prefix(4);
    return path;
}

inline bool IsFreeCycle(std::string_view path, bool run) {
    return CanonicalPath(path) == (run ? "objects/gameplay_keep/gPlayerAnim_link_normal_run_free"
                                       : "objects/gameplay_keep/gPlayerAnim_link_normal_walk_free");
}

inline bool IsArmedRun(std::string_view path) {
    path = CanonicalPath(path);
    return path == "objects/gameplay_keep/gPlayerAnim_link_fighter_run" ||
           path == "objects/gameplay_keep/gPlayerAnim_link_fighter_run_long" ||
           path == "objects/object_link_boy/AdultDinV6/SwordContact/run_long";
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

constexpr int FreeIdleFrames = 89;
constexpr int FreeStopFrames = 11;

inline std::string SeasonalClipPath(std::string_view outfit, bool adult, std::string_view clip) {
    outfit = CanonicalPath(outfit);
    const std::string_view root = adult ? "objects/seasonal_outfits/din/adult/" : "objects/seasonal_outfits/din/child/";
    const std::string_view skeleton = adult ? "/gLinkAdultSkel" : "/gLinkChildSkel";
    if (!outfit.starts_with(root) || !outfit.ends_with(skeleton) || outfit.size() < root.size() + skeleton.size())
        return {};
    const auto season = outfit.substr(root.size(), outfit.size() - root.size() - skeleton.size());
    if (season != "spring" && season != "summer" && season != "autumn" && season != "winter")
        return {};
    return std::string(outfit.substr(0, outfit.size() - skeleton.size())) + "/Animations/" + std::string(clip);
}
} // namespace LinkLocomotion
