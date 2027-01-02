#pragma once
#include "DinTwoHandRigs.h"
#include <cstring>
#include <iterator>
#include <string_view>

namespace DinSwordArms {
#include "DinSwordArmData.inc"
static_assert(std::size(sDinSwordArms) == std::size(sDinTwoHandRigs));
static_assert(sizeof(Vec3s) * 6 == sizeof(sDinSwordArms[0][0]));

inline int Sample(std::string_view path, int frame) {
    constexpr std::string_view native = "objects/gameplay_keep/gPlayerAnim_link_fighter_";
    constexpr std::string_view standalone = "objects/object_link_boy/AdultDinV6/SwordContact/";
    if (frame < 0)
        return -1;
    if (path.starts_with(native))
        path.remove_prefix(native.size());
    else if (path.starts_with(standalone))
        path.remove_prefix(standalone.size());
    else
        return -1;
    if (path == "wait_long" && frame < 89)
        return 0;
    if (path == "walk_long" && frame < 29)
        return 1 + frame;
    if (path == "run_long" && frame < 20)
        return 30 + frame;
    if (path == "walk_endL_long" && frame < 11)
        return 50 + frame;
    if (path == "walk_endR_long" && frame < 11)
        return 61 + frame;
    return -1;
}

// Use the same upper pivot as the accepted FreeRun assets when only the
// stock leg animation is available. Standard and Physics share one track.
// All seasonal outfits share the other, also used for the young baseline.
// clang-format off
inline constexpr Vec3s kAdultRunPivot[] = {
    { 16937, -568, 16463 },
    { 16965, -570, 16390 },
    { 16914, -574, 16317 },
    { 16795, -576, 16253 },
    { 16633, -576, 16203 },
    { 16450, -575, 16171 },
    { 16260, -572, 16163 },
    { 16081, -568, 16180 },
    { 15933, -566, 16218 },
    { 15838, -567, 16274 },
    { 15823, -569, 16341 },
    { 15863, -572, 16412 },
    { 15856, -575, 16488 },
    { 15988, -576, 16547 },
    { 16174, -576, 16587 },
    { 16380, -573, 16606 },
    { 16580, -570, 16601 },
    { 16741, -567, 16573 },
    { 16834, -566, 16528 },
    { 16937, -568, 16463 },
};
inline constexpr Vec3s kOutfitRunPivot[] = {
    { 16927, -1842, 16464 },
    { 16964, -1844, 16390 },
    { 16922, -1848, 16316 },
    { 16811, -1850, 16251 },
    { 16655, -1850, 16200 },
    { 16476, -1849, 16168 },
    { 16287, -1846, 16160 },
    { 16106, -1842, 16177 },
    { 15954, -1840, 16216 },
    { 15852, -1841, 16272 },
    { 15828, -1843, 16340 },
    { 15860, -1846, 16412 },
    { 15843, -1849, 16489 },
    { 15968, -1850, 16549 },
    { 16149, -1850, 16590 },
    { 16353, -1847, 16609 },
    { 16553, -1844, 16604 },
    { 16718, -1841, 16576 },
    { 16816, -1840, 16530 },
    { 16927, -1842, 16464 },
};
// clang-format on
static_assert(std::size(kAdultRunPivot) == 20 && std::size(kOutfitRunPivot) == 20);

inline const Vec3s* RunPivots(int rig) {
    constexpr int adultBaseline = 1; // sDinTwoHandRigs
    return rig == adultBaseline ? kAdultRunPivot : kOutfitRunPivot;
}

inline int Copy(void** skeleton, int sample, Vec3s* destination) {
    if (!skeleton || !destination || sample < 0 || sample >= static_cast<int>(std::size(sDinSwordArms[0])))
        return -1;
    constexpr int firstArm = 14;
    int16_t offsets[6][3];
    for (int i = 0; i < 6; ++i) {
        const auto* limb = static_cast<const LodLimb*>(skeleton[firstArm - 1 + i]);
        if (!limb)
            return -1;
        std::memcpy(offsets[i], &limb->jointPos, sizeof(offsets[i]));
    }
    const int rig = DinTwoHand_RigIndex(offsets);
    if (rig >= 0)
        std::memcpy(destination + firstArm, sDinSwordArms[rig][sample], sizeof(sDinSwordArms[rig][sample]));
    return rig;
}
} // namespace DinSwordArms
