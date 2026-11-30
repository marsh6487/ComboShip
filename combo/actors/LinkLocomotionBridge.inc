// Each host supplies its native animation header, player eligibility and age.
#include "LinkLocomotion.h"
#include "LinkLocomotionPolicy.h"
#include "mods/pak_loader/pak_loader.h"
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>
#include <array>
#include <map>

namespace {
enum class LinkCycle { Walk, Run, Idle, StopLeft, StopRight };

PrivateLinkAnimationHeader* LinkLocomotion_LoadPrivate(LinkCycle cycle, bool adult, const char* outfit) {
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
    static std::array<Selection, 10> selections{};
    const bool alt = manager->IsAltAssetsEnabled();
    const auto revision = archives->GetMountRevision();
    const bool idle = cycle == LinkCycle::Idle;
    const bool leftStop = cycle == LinkCycle::StopLeft;
    const bool stop = leftStop || cycle == LinkCycle::StopRight;
    const bool run = cycle == LinkCycle::Run;
    const std::string_view route = outfit ? outfit : "";
    auto& selected = selections[2 * static_cast<size_t>(cycle) + (adult ? 1 : 0)];
    if (selected.archives.lock() == archives && selected.revision == revision && selected.alt == alt &&
        selected.outfit == route)
        return selected.header;

    selected = { archives, revision, alt, std::string(route), nullptr };
    const auto path = idle || stop
                          ? LinkLocomotion::SeasonalClipPath(route, adult, idle ? "FreeIdle3DS"
                                                                     : leftStop ? "FreeStopL3DS" : "FreeStopR3DS")
                          : LinkLocomotion::ClipPath(adult, run, outfit);
    const auto contains = [&archives](const std::string& name) {
        return archives->HasFile(name) || archives->HasFile(name + ".meta");
    };
    if (path.empty() || (!contains(path) && !(alt && contains("alt/" + path))))
        return nullptr;

    const auto frameCount = static_cast<s16>(idle ? LinkLocomotion::FreeIdleFrames
                                                   : stop ? LinkLocomotion::FreeStopFrames : LinkLocomotion::Frames(run));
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
} // namespace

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
    LinkCycle cycle;
    if (path == "objects/gameplay_keep/gPlayerAnim_link_normal_wait_free")
        cycle = LinkCycle::Idle;
    else if (path == "objects/gameplay_keep/gPlayerAnim_link_normal_walk_endL_free")
        cycle = LinkCycle::StopLeft;
    else if (path == "objects/gameplay_keep/gPlayerAnim_link_normal_walk_endR_free")
        cycle = LinkCycle::StopRight;
    else
        return original;
    if (frame >= (cycle == LinkCycle::Idle ? LinkLocomotion::FreeIdleFrames : LinkLocomotion::FreeStopFrames))
        return original;

    Player* player = GET_PLAYER(play);
    if (!ZeldaRun_Eligible(player) || player->csAction != PLAYER_CSACTION_NONE ||
        play->csCtx.state != CS_STATE_IDLE || player->getItemId != GI_NONE || player->heldActor ||
        (player->stateFlags1 & PLAYER_STATE1_CARRYING_ACTOR) ||
        player->heldItemAction != PLAYER_IA_NONE || player->itemAction != PLAYER_IA_NONE ||
        (frameTable != player->skelAnime.jointTable && frameTable != player->skelAnime.morphTable)) {
        return original;
    }

    const char* outfit = PakLoader_GetSeasonalSkeletonPath();
    if (!outfit)
        return original;
    auto* selected = LinkLocomotion_LoadPrivate(cycle, ZeldaRun_Adult(), outfit);
    return selected ? selected : original;
}
