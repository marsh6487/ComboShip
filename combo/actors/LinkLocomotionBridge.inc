// Each host supplies its native animation header, player eligibility and age.
#include "LinkLocomotion.h"
#include "DinSwordArms.h"
#include "LinkLocomotionPolicy.h"
#include "mods/pak_loader/pak_loader.h"
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>
#include <array>
#include <cstring>
#include <map>

namespace {
enum class LinkCycle { Walk, Run, Idle, StopLeft, StopRight, HeldIdle, HeldWalk, HeldRun,
                       HeldStopLeft, HeldStopRight, Count };

struct SeasonalClip {
    LinkCycle cycle;
    std::string_view native;
    std::string_view asset;
    int frames;
};

constexpr SeasonalClip kHeldIdle = { LinkCycle::HeldIdle, "fighter_wait_long", "HeldIdle", 89 };
constexpr SeasonalClip kHeldWalk = { LinkCycle::HeldWalk, "fighter_walk_long", "HeldWalk",
                                      LinkLocomotion::Frames(false) };
constexpr SeasonalClip kHeldRun = { LinkCycle::HeldRun, "fighter_run_long", "HeldRun",
                                     LinkLocomotion::Frames(true) };

constexpr SeasonalClip kSeasonalClips[] = {
    { LinkCycle::Idle, "normal_wait_free", "FreeIdle3DS", LinkLocomotion::FreeIdleFrames },
    { LinkCycle::StopLeft, "normal_walk_endL_free", "FreeStopL3DS", LinkLocomotion::FreeStopFrames },
    { LinkCycle::StopRight, "normal_walk_endR_free", "FreeStopR3DS", LinkLocomotion::FreeStopFrames },
    kHeldIdle,
    kHeldWalk,
    kHeldRun,
    { LinkCycle::HeldStopLeft, "fighter_walk_endL_long", "HeldStopL", LinkLocomotion::FreeStopFrames },
    { LinkCycle::HeldStopRight, "fighter_walk_endR_long", "HeldStopR", LinkLocomotion::FreeStopFrames },
};

PrivateLinkAnimationHeader* LinkLocomotion_LoadPrivate(LinkCycle cycle, bool adult, const char* outfit,
                                                         const SeasonalClip* seasonal = nullptr) {
    auto context = Ship::Context::GetRawInstance();
    auto manager = context ? context->GetResourceManager() : nullptr;
    auto archives = manager ? manager->GetArchiveManager() : nullptr;
    if (!archives)
        return nullptr;

    // Cache misses as well as hits so ordinary movement does not probe archives every frame.
    struct Selection {
        std::weak_ptr<Ship::ArchiveManager> archives;
        uint64_t revision;
        bool alt;
        std::string outfit;
        PrivateLinkAnimationHeader* header;
    };
    static std::array<Selection, 2 * static_cast<size_t>(LinkCycle::Count)> selections{};
    const bool alt = manager->IsAltAssetsEnabled();
    const auto revision = archives->GetMountRevision();
    const bool run = cycle == LinkCycle::Run;
    const std::string_view route = outfit ? outfit : "";
    auto& selected = selections[2 * static_cast<size_t>(cycle) + (adult ? 1 : 0)];
    if (selected.archives.lock() == archives && selected.revision == revision && selected.alt == alt &&
        selected.outfit == route)
        return selected.header;

    selected = { archives, revision, alt, std::string(route), nullptr };
    const auto path = seasonal ? LinkLocomotion::SeasonalClipPath(route, adult, seasonal->asset)
                               : LinkLocomotion::ClipPath(adult, run, outfit);
    const auto contains = [&archives](const std::string& name) {
        return archives->HasFile(name) || archives->HasFile(name + ".meta");
    };
    if (path.empty() || (!contains(path) && !(alt && contains("alt/" + path))))
        return nullptr;

    const auto frameCount = static_cast<s16>(seasonal ? seasonal->frames : LinkLocomotion::Frames(run));
    auto clip = std::dynamic_pointer_cast<SOH::PlayerAnimation>(manager->LoadResource(path));
    constexpr size_t wordsPerFrame = PLAYER_LIMB_MAX * 3 + 1;
    if (!clip || clip->GetPointerSize() != frameCount * wordsPerFrame * sizeof(int16_t) || !clip->GetPointer())
        return nullptr;

    // Native animation state can retain this header through an asset switch.
    // Keep both the header and the exact backing clip alive.
    struct HeldClip {
        std::shared_ptr<SOH::PlayerAnimation> resource;
        PrivateLinkAnimationHeader header;
    };
    static std::map<const SOH::PlayerAnimation*, HeldClip> clips;
    const auto* identity = clip.get();
    PrivateLinkAnimationHeader header = { { frameCount }, { clip->GetPointer() } };
    selected.header = &clips.try_emplace(identity, HeldClip{ std::move(clip), header }).first->second.header;
    return selected.header;
}

bool LinkLocomotion_CanUseSeasonalPose(PlayState* play, Player* player) {
    return ZeldaRun_Eligible(player) && player->csAction == PLAYER_CSACTION_NONE &&
           play->csCtx.state == CS_STATE_IDLE && player->getItemId == GI_NONE && !player->heldActor &&
           !(player->stateFlags1 & PLAYER_STATE1_CARRYING_ACTOR);
}
} // namespace

extern "C" int LinkLocomotion_UsesArmedStride(PlayState* play, Player* player) {
    return play && play == gPlayState && LinkLocomotion_CanUseSeasonalPose(play, player) &&
           player->skelAnime.limbCount == PLAYER_LIMB_MAX &&
           (player->actor.bgCheckFlags & (BGCHECKFLAG_GROUND | BGCHECKFLAG_WATER)) == BGCHECKFLAG_GROUND &&
           player->meleeWeaponState == 0 &&
           player->itemAction != PLAYER_IA_NONE && player->itemAction == player->heldItemAction &&
           (player->modelAnimType == PLAYER_ANIMTYPE_1 || player->modelAnimType == PLAYER_ANIMTYPE_3);
}

extern "C" void LinkLocomotion_CopyArmedStride(PlayState* play, void* original, int frame, int limbCount,
                                              void* frameTable) {
    if (!play || play != gPlayState || !original || limbCount != PLAYER_LIMB_MAX || !frameTable || frame < 0 ||
        !ResourceMgr_OTRSigCheck(static_cast<char*>(original))) {
        return;
    }
    Player* player = GET_PLAYER(play);
    const auto path = LinkLocomotion::CanonicalPath(static_cast<const char*>(original));
    int swordRig = -1;
    const char* outfit = PakLoader_GetSeasonalSkeletonPath();
    constexpr size_t frameSize = sizeof(Vec3s) * PLAYER_LIMB_MAX + sizeof(int16_t);
    // Inject the six fitted joints before interpolation. The stride copy below
    // only replaces lower-body joints and never owns the weapon animation.
    if (player && ZeldaRun_UsesDinGrip(player) &&
        player->skelAnime.limbCount == PLAYER_LIMB_MAX && LinkLocomotion_CanUseSeasonalPose(play, player) &&
        (frameTable == player->skelAnime.jointTable || frameTable == player->skelAnime.morphTable ||
         ZeldaRun_IsLocomotionBlendTable(player, frameTable))) {
        const int sample = DinSwordArms::Sample(path, frame);
        if (sample >= 0 && player->heldItemAction != PLAYER_IA_DEKU_STICK)
            swordRig = DinSwordArms::Copy(ZeldaRun_SwordSkeleton(player), sample, static_cast<Vec3s*>(frameTable));
        // The seasonal held cycle has a pronounced arm swing. When the active
        // mesh is not one of the measured sword rigs (or is holding a stick),
        // retain its own fitted idle grip through the grounded walk/run cycle.
        if (swordRig < 0 && outfit && LinkLocomotion_UsesArmedStride(play, player) &&
            (path.ends_with("fighter_run_long") || path.ends_with("fighter_walk_long"))) {
            if (const auto* idle = LinkLocomotion_LoadPrivate(kHeldIdle.cycle, ZeldaRun_Adult(), outfit, &kHeldIdle)) {
                const auto* pose = static_cast<const Vec3s*>(LinkLocomotion_FrameData(idle));
                auto* destination = static_cast<Vec3s*>(frameTable);
                // Both native limb maps use the same contiguous six arm joints.
                for (int joint = 14; joint <= 19; ++joint)
                    destination[joint] = pose[joint];
            }
        }
    }
    if (frame >= LinkLocomotion::Frames(true) || !LinkLocomotion::IsArmedRun(path) ||
        !LinkLocomotion_UsesArmedStride(play, player) ||
        (frameTable != player->skelAnime.jointTable && frameTable != player->skelAnime.morphTable &&
         !ZeldaRun_IsLocomotionBlendTable(player, frameTable))) {
        return;
    }

    constexpr char freeRun[] = "__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_run_free";
    const auto* clip = LinkLocomotion_LoadPrivate(LinkCycle::Run, ZeldaRun_Adult(), outfit);
    const bool privateRun = clip && outfit;
    const bool useDinPivot = !clip && swordRig >= 0;
    if (!clip) {
        clip = reinterpret_cast<const PrivateLinkAnimationHeader*>(ResourceMgr_LoadAnimByName(freeRun));
    }
    // Keep root translation and held grip from the weapon animation.
    // The free-run pivot and leg joints use the same phase as the native weapon cycle.
    constexpr size_t start = PLAYER_LIMB_ROOT * sizeof(Vec3s);
    constexpr size_t size = (kLinkLocomotionUpperPivot + 1 - PLAYER_LIMB_ROOT) * sizeof(Vec3s);
    if (clip && clip->common.frameCount == LinkLocomotion::Frames(true) && LinkLocomotion_FrameData(clip)) {
        const auto* source = static_cast<const char*>(LinkLocomotion_FrameData(clip));
        std::memcpy(static_cast<char*>(frameTable) + start, source + frame * frameSize + start, size);
        // Head rotation is independent of weapon contact. Match the same
        // seasonal free-run gaze instead of the stock long-weapon head tilt.
        if (privateRun && ZeldaRun_UsesDinGrip(player)) {
            constexpr size_t head = PLAYER_LIMB_HEAD * sizeof(Vec3s);
            std::memcpy(static_cast<char*>(frameTable) + head, source + frame * frameSize + head, sizeof(Vec3s));
        }
    }
    if (useDinPivot)
        static_cast<Vec3s*>(frameTable)[kLinkLocomotionUpperPivot] = DinSwordArms::RunPivots(swordRig)[frame];
}

extern "C" int LinkLocomotion_UsesFittedHeldCycles(PlayState* play, Player* player) {
    if (!play || play != gPlayState || !LinkLocomotion_CanUseSeasonalPose(play, player) ||
        player->skelAnime.limbCount != PLAYER_LIMB_MAX || player->modelAnimType != PLAYER_ANIMTYPE_3 ||
        !ZeldaRun_UsesDinGrip(player)) {
        return 0;
    }

    const char* outfit = PakLoader_GetSeasonalSkeletonPath();
    const bool adult = ZeldaRun_Adult();
    return outfit && LinkLocomotion_LoadPrivate(kHeldWalk.cycle, adult, outfit, &kHeldWalk) &&
           LinkLocomotion_LoadPrivate(kHeldRun.cycle, adult, outfit, &kHeldRun);
}

extern "C" void* LinkLocomotion_SelectPrivate(Player* player, void* original, int run) {
    if (!original || !ZeldaRun_Eligible(player) || player->skelAnime.limbCount != PLAYER_LIMB_MAX ||
        player->csAction != PLAYER_CSACTION_NONE || gPlayState->csCtx.state != CS_STATE_IDLE ||
        !ResourceMgr_OTRSigCheck(static_cast<char*>(original)) ||
        !LinkLocomotion::IsFreeCycle(static_cast<const char*>(original), run)) {
        return original;
    }

    auto* selected = LinkLocomotion_LoadPrivate(run ? LinkCycle::Run : LinkCycle::Walk, ZeldaRun_Adult(),
                                               PakLoader_GetSeasonalSkeletonPath());
    return selected ? selected : original;
}

extern "C" void* LinkLocomotion_SelectSeasonalFrame(PlayState* play, void* original, int frame, int limbCount,
                                                     const void* frameTable) {
    if (!play || play != gPlayState || !original || limbCount != PLAYER_LIMB_MAX || !frameTable || frame < 0 ||
        !ResourceMgr_OTRSigCheck(static_cast<char*>(original))) {
        return original;
    }

    const auto path = LinkLocomotion::CanonicalPath(static_cast<const char*>(original));
    constexpr std::string_view prefix = "objects/gameplay_keep/gPlayerAnim_link_";
    if (!path.starts_with(prefix))
        return original;
    const auto name = path.substr(prefix.size());
    const SeasonalClip* seasonal = nullptr;
    for (const auto& clip : kSeasonalClips) {
        if (clip.native == name) {
            seasonal = &clip;
            break;
        }
    }
    if (!seasonal || frame >= seasonal->frames)
        return original;

    Player* player = GET_PLAYER(play);
    if (!LinkLocomotion_CanUseSeasonalPose(play, player)) {
        return original;
    }
    const bool ordinaryDestination = frameTable == player->skelAnime.jointTable ||
                                     frameTable == player->skelAnime.morphTable;
    if (seasonal->cycle >= LinkCycle::HeldIdle) {
        if (!ZeldaRun_UsesDinGrip(player) ||
            (!ordinaryDestination && !ZeldaRun_IsLocomotionBlendTable(player, frameTable))) {
            return original;
        }
    } else if (!ordinaryDestination || player->heldItemAction != PLAYER_IA_NONE || player->itemAction != PLAYER_IA_NONE) {
        return original;
    }

    const char* outfit = PakLoader_GetSeasonalSkeletonPath();
    if (!outfit)
        return original;
    auto* selected = LinkLocomotion_LoadPrivate(seasonal->cycle, ZeldaRun_Adult(), outfit, seasonal);
    return selected ? selected : original;
}
