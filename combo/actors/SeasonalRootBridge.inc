// Shared load and mount-scoped cache for private seasonal root anchors.
#include "../emotes/EmoteBridge.h"
#include "LinkLocomotionPolicy.h"
#include <algorithm>
#include <bit>
#include <vector>

namespace {
struct SolePoint {
    u16 firstLimb;
    u16 secondLimb;
    u16 secondWeight;
    Vec3f first;
    Vec3f second;
};

struct SeasonalRootCache {
    std::weak_ptr<Ship::ArchiveManager> archive;
    uint64_t revision = 0;
    bool alt = false;
    std::string route;
    std::optional<Vec3f> anchor;
    std::optional<std::vector<SolePoint>> solePoints;
    const Player* returningToIdle = nullptr;
    std::optional<u32> idleReleaseStart;
};
SeasonalRootCache seasonalRootCache;

std::vector<SolePoint> LoadSeasonalSolePoints(std::string_view route) {
    const auto root = route.substr(7, route.rfind('/') - 7);
    const auto resource = std::dynamic_pointer_cast<SOH::Array>(
        PlayerFlexSkin_Load(std::string(root) + "/Animations/GroundContactPoints"));
    constexpr size_t kHeaderWords = 2;
    constexpr size_t kPointWords = 9;
    if (!resource || resource->ArrayType != SOH::ArrayResourceType::Scalar ||
        resource->ArrayScalarType != SOH::ScalarType::ZSCALAR_U16 || resource->ArrayCount != resource->Scalars.size())
        return {};

    const auto& words = resource->Scalars;
    if (words.size() <= kHeaderWords || words.size() > kHeaderWords + 128 * kPointWords ||
        (words.size() - kHeaderWords) % kPointWords || words[0].u16 != 0x5046 || words[1].u16 != 1)
        return {};

    std::vector<SolePoint> points;
    for (size_t i = kHeaderWords; i < words.size(); i += kPointWords) {
        if (words[i].u16 > 8 || words[i + 1].u16 > 8 || words[i + 2].u16 > 16)
            return {};
        const auto point = [&words](size_t start) -> Vec3f {
            return {
                static_cast<f32>(std::bit_cast<s16>(words[start].u16)),
                static_cast<f32>(std::bit_cast<s16>(words[start + 1].u16)),
                static_cast<f32>(std::bit_cast<s16>(words[start + 2].u16)),
            };
        };
        points.push_back({ words[i].u16, words[i + 1].u16, words[i + 2].u16, point(i + 3), point(i + 6) });
    }
    return points;
}

enum class StandingClip { None, Idle, Fidget, Ocarina };

StandingClip ClassifyStandingClip(const SkelAnime& animation, bool child) {
    auto* name = static_cast<char*>(animation.animation);
    if (!name || !ResourceMgr_OTRSigCheck(name))
        return StandingClip::None;
    constexpr std::string_view prefix = "objects/gameplay_keep/gPlayerAnim_link_";
    auto path = LinkLocomotion::CanonicalPath(name);
    if (!path.starts_with(prefix))
        return StandingClip::None;
    path.remove_prefix(prefix.size());
    if (path == "normal_okarina_start" || path == "normal_okarina_swing" || path == "normal_okarina_end")
        return StandingClip::Ocarina;
    if (path.ends_with("_20f") &&
        (path.starts_with("normal_wait_type") || path.starts_with("normal_waitF_type") ||
         path.starts_with("wait_item") || path.starts_with("waitF_item") ||
         (child && (path.starts_with("wait_type") || path.starts_with("waitF_type") ||
                    path.starts_with("wait_heat") || path.starts_with("waitF_heat")))))
        return StandingClip::Fidget;
    if (path.starts_with("normal_wait") || (child && path == "fighter_wait_long"))
        return StandingClip::Idle;
    return StandingClip::None;
}

f32 SoleHeight(const MtxF& pose, const Vec3f& point) {
    return pose.yw + pose.yx * point.x + pose.yy * point.y + pose.yz * point.z;
}

void LocalLimbMatrix(MtxF& result, const Vec3s& rotation, f32 x, f32 y, f32 z) {
#ifdef PLAYER_STATE2_USING_OCARINA
    SkinMatrix_SetRotateRPYTranslate(&result, rotation.x, rotation.y, rotation.z, x, y, z);
#else
    SkinMatrix_SetTranslateRotateZYX(&result, rotation.x, rotation.y, rotation.z, x, y, z);
#endif
}
} // namespace

extern "C" bool PlayerFlexSkin_LoadSeasonalRoot(PlayState* play, const void* actor, void** skeleton,
                                                const Vec3s* joints, Vec3f* anchor) {
    if (!play || play != gPlayState || !actor || actor != GET_PLAYER(play) || !skeleton || !joints || !anchor ||
        joints != GET_PLAYER(play)->skelAnime.jointTable)
        return false;

    const char* active = PakLoader_GetSeasonalSkeletonPath();
    const char* drawn = PakLoader_GetSkinSkeletonPath(skeleton);
    if (!active || !drawn || std::string_view(active) != drawn)
        return false;
    const std::string_view route(active);
    if (!route.starts_with("__OTR__objects/seasonal_outfits/"))
        return false;

    auto context = Ship::Context::GetRawInstance();
    auto manager = context ? context->GetResourceManager() : nullptr;
    auto archives = manager ? manager->GetArchiveManager() : nullptr;
    if (!archives)
        return false;

    const auto revision = archives->GetMountRevision();
    const bool alt = manager->IsAltAssetsEnabled();
    if (seasonalRootCache.archive.lock() != archives || seasonalRootCache.revision != revision ||
        seasonalRootCache.alt != alt || seasonalRootCache.route != route) {
        seasonalRootCache = {};
        seasonalRootCache.archive = archives;
        seasonalRootCache.revision = revision;
        seasonalRootCache.alt = alt;
        seasonalRootCache.route = route;
        const auto root = route.substr(7, route.rfind('/') - 7);
        const auto resource = std::dynamic_pointer_cast<SOH::Array>(
            PlayerFlexSkin_Load(std::string(root) + "/Animations/RootAnchor"));
        if (resource && resource->ArrayType == SOH::ArrayResourceType::Scalar &&
            resource->ArrayScalarType == SOH::ScalarType::ZSCALAR_U16 &&
            resource->ArrayCount == 5 && resource->Scalars.size() == 5 &&
            resource->Scalars[0].u16 == 0x5253 && resource->Scalars[1].u16 == 1) {
            seasonalRootCache.anchor = Vec3f{
                static_cast<f32>(std::bit_cast<s16>(resource->Scalars[2].u16)),
                static_cast<f32>(std::bit_cast<s16>(resource->Scalars[3].u16)),
                static_cast<f32>(std::bit_cast<s16>(resource->Scalars[4].u16)),
            };
        }
    }
    if (!seasonalRootCache.anchor)
        return false;
    *anchor = *seasonalRootCache.anchor;
    return true;
}

extern "C" f32 PlayerFlexSkin_SeasonalGroundOffset(PlayState* play, void** skeleton, const Vec3s* joints,
                                                   const Vec3f* position) {
    const Player& player = *GET_PLAYER(play);
    auto& returning = seasonalRootCache.returningToIdle;
    const bool child = seasonalRootCache.route.ends_with("/gLinkChildSkel");
    if (player.skelAnime.limbCount != PLAYER_LIMB_MAX || !(player.actor.bgCheckFlags & BGCHECKFLAG_GROUND) ||
        !PlayerFlexSkin_SeasonalIdleHostEligible(player) ||
        (child && (player.csAction != PLAYER_CSACTION_NONE || play->csCtx.state != CS_STATE_IDLE))) {
        returning = nullptr;
        return 0.f;
    }
    const auto emote = ComboEmotes_GroundPose();
    if (emote == COMBO_EMOTE_AIR_POSE) {
        if (child)
            returning = nullptr;
        return 0.f;
    }
    const auto clip = ClassifyStandingClip(player.skelAnime, child);
    const bool action = emote == COMBO_EMOTE_FLOOR_POSE || clip == StandingClip::Fidget || clip == StandingClip::Ocarina;
    auto& release = seasonalRootCache.idleReleaseStart;
    if (action) {
        returning = &player;
        release.reset();
    } else if (returning != &player || clip != StandingClip::Idle) {
        returning = nullptr;
        return 0.f;
    }

    // A blended pose can pass the normal sole height before the morph ends.
    // Keep contact through the morph, then ease out any remaining correction.
    f32 contactWeight = 1.f;
    if (child && !action && player.skelAnime.morphWeight <= 0.f) {
        constexpr u32 releaseFrames = 6;
        if (!release)
            release = play->gameplayFrames;
        const u32 elapsed = play->gameplayFrames - *release;
        if (elapsed >= releaseFrames) {
            returning = nullptr;
            return 0.f;
        }
        const f32 remaining = 1.f - static_cast<f32>(elapsed) / releaseFrames;
        contactWeight = remaining * remaining * (3.f - 2.f * remaining);
    }

    // The same draw has already verified the selected skeleton and resolved
    // its mount revision. Load the matching sole probes only on first use.
    auto& contact = seasonalRootCache.solePoints;
    if (!contact)
        contact = LoadSeasonalSolePoints(seasonalRootCache.route);
    if (contact->empty())
        return 0.f;

    // Native player limbs from the root through both feet. Measure in model
    // space so the correction follows the pose through native animation blends.
    constexpr unsigned parents[] = { 0, 0, 1, 2, 3, 4, 2, 6, 7 };
    MtxF poses[std::size(parents)];
    LocalLimbMatrix(poses[0], joints[1], position->x, position->y, position->z);
    for (size_t i = 1; i < std::size(parents); ++i) {
        const auto& limb = *static_cast<const LodLimb*>(skeleton[i]);
        MtxF local;
        LocalLimbMatrix(local, joints[i + 1], limb.jointPos.x, limb.jointPos.y, limb.jointPos.z);
        SkinMatrix_MtxFMtxFMult(&poses[parents[i]], &local, &poses[i]);
    }

    f32 lowest = 32767.f;
    for (const auto& point : *contact) {
        const f32 first = SoleHeight(poses[point.firstLimb], point.first);
        const f32 second = SoleHeight(poses[point.secondLimb], point.second);
        lowest = std::min(lowest, first + (second - first) * (point.secondWeight / 16.f));
    }
    // Match the idle clips' positive sub-vertex clearance. Ignore unrelated
    // skeletons or incompatible poses that would require extreme corrections.
    if (!child && !action && lowest >= -2.f && lowest <= 5.f)
        returning = nullptr;
    return lowest >= -600.f && lowest <= 600.f ? contactWeight * (1.5f - lowest) : 0.f;
}
