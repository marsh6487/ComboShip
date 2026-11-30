// Each host supplies its native animation header, player eligibility and age.
#include "LinkLocomotion.h"
#include "LinkLocomotionPolicy.h"
#include "mods/pak_loader/pak_loader.h"
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>
#include <array>
#include <map>

extern "C" void* LinkLocomotion_SelectPrivate(Player* player, void* original, int run) {
    if (!original || !ZeldaRun_Eligible(player) || player->skelAnime.limbCount != PLAYER_LIMB_MAX ||
        player->csAction != PLAYER_CSACTION_NONE || gPlayState->csCtx.state != CS_STATE_IDLE ||
        !ResourceMgr_OTRSigCheck(static_cast<char*>(original)) ||
        !LinkLocomotion::IsFreeCycle(static_cast<const char*>(original), run)) {
        return original;
    }

    auto context = Ship::Context::GetRawInstance();
    auto manager = context ? context->GetResourceManager() : nullptr;
    auto archives = manager ? manager->GetArchiveManager() : nullptr;
    if (!archives)
        return original;

    // Cache misses as well as hits so ordinary movement does not probe archives every frame.
    struct Selection {
        std::weak_ptr<Ship::ArchiveManager> archives;
        uint64_t revision;
        bool alt;
        std::string outfit;
        PrivateLinkAnimationHeader* header;
    };
    static std::array<Selection, 4> selections{};
    const bool adult = ZeldaRun_Adult();
    const bool alt = manager->IsAltAssetsEnabled();
    const auto revision = archives->GetMountRevision();
    const char* outfit = PakLoader_GetSeasonalSkeletonPath();
    auto& selected = selections[(adult ? 2 : 0) + (run ? 1 : 0)];
    const std::string_view route = outfit ? outfit : "";
    if (selected.archives.lock() == archives && selected.revision == revision && selected.alt == alt &&
        selected.outfit == route)
        return selected.header ? selected.header : original;

    selected = { archives, revision, alt, std::string(route), nullptr };
    const auto path = LinkLocomotion::ClipPath(adult, run, outfit);
    const auto contains = [&archives](const std::string& name) {
        return archives->HasFile(name) || archives->HasFile(name + ".meta");
    };
    if (path.empty() || (!contains(path) && !(alt && contains("alt/" + path))))
        return original;

    auto clip = std::dynamic_pointer_cast<SOH::PlayerAnimation>(manager->LoadResource(path));
    const auto frameCount = static_cast<s16>(LinkLocomotion::Frames(run));
    constexpr size_t wordsPerFrame = PLAYER_LIMB_MAX * 3 + 1;
    if (!clip || clip->GetPointerSize() != frameCount * wordsPerFrame * sizeof(int16_t) || !clip->GetPointer())
        return original;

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
