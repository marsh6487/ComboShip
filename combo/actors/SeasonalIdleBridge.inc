// Shared draw resolver, included by each host after its form and camera gates.
#include "SeasonalIdle.h"
#include "LinkLocomotionPolicy.h"
#include "SeasonalOutfits.h"
#include <bit>
#include <string_view>

namespace {
bool SeasonalIdle_IsFinite(float value) {
    return (std::bit_cast<uint32_t>(value) & 0x7f800000u) != 0x7f800000u;
}

template <typename ActorType>
float SeasonalIdle_Speed(const ActorType& actor) {
    if constexpr (requires { actor.speedXZ; })
        return actor.speedXZ;
    else
        return actor.speed;
}

Gfx* SeasonalIdle_LoadDisplayList(const std::string& path) {
    const auto display = std::dynamic_pointer_cast<Fast::DisplayList>(PlayerFlexSkin_Load(path));
    return display && display->GetPointerSize() ? display->GetPointer() : nullptr;
}

void SeasonalIdle_RecordMountedOpenHand(SeasonalIdleDraw* idle, const std::string& root, int hand) {
    const std::string normal = root + (hand == 0 ? "/gLinkAdultLeftHand" : "/gLinkAdultRightHand");
    idle->ordinary[hand][0] = SeasonalIdle_LoadDisplayList(normal + "NearDL");
    idle->ordinary[hand][1] = SeasonalIdle_LoadDisplayList(normal + "FarDL");
}
} // namespace

extern "C" void PlayerFlexSkin_LoadSeasonalIdle(PlayState* play, const void* actor, void** skeleton, Vec3s* joints,
                                                SeasonalIdleDraw* idle) {
    if (!play || play != gPlayState || !actor || actor != GET_PLAYER(play) || !skeleton || !joints)
        return;

    const Player* player = GET_PLAYER(play);
    const SkelAnime& animation = player->skelAnime;
    if (joints != animation.jointTable || animation.limbCount != PLAYER_LIMB_MAX)
        return;

    const char* active = PakLoader_GetSeasonalSkeletonPath();
    const char* routed = PakLoader_GetSkinSkeletonPath(skeleton);
    if (!active || !routed || std::string_view(active) != routed)
        return;
    const std::string_view route(active);
    const bool adult = SeasonalOutfits::Season(active, true) >= 0;
    if (!adult && SeasonalOutfits::Season(active, false) < 0)
        return;

    const bool summerDin = route == "__OTR__objects/seasonal_outfits/din/adult/summer/gLinkAdultSkel";
    if (summerDin) {
        // OoT resolves these open-hand resources to display-list pointers before
        // skinning. Recognize the body-owned pointers even when the outfit has
        // no optional idle-arm clip or a transition temporarily disables it.
        const std::string root(route.substr(7, route.rfind('/') - 7));
        SeasonalIdle_RecordMountedOpenHand(idle, root, 0);
        SeasonalIdle_RecordMountedOpenHand(idle, root, 1);
    }

    if (player->csAction != PLAYER_CSACTION_NONE || play->csCtx.state != CS_STATE_IDLE ||
        player->getItemId != GI_NONE || player->heldItemAction != PLAYER_IA_NONE ||
        player->itemAction != PLAYER_IA_NONE || player->heldActor || player->leftHandType != PLAYER_MODELTYPE_LH_OPEN ||
        player->rightHandType != PLAYER_MODELTYPE_RH_OPEN || (player->stateFlags1 & PLAYER_STATE1_CARRYING_ACTOR) ||
        !PlayerFlexSkin_SeasonalIdleHostEligible(*player) || !animation.animation ||
        !ResourceMgr_OTRSigCheck(static_cast<char*>(animation.animation)))
        return;

    constexpr std::string_view kFreeIdle = "objects/gameplay_keep/gPlayerAnim_link_normal_wait_free";
    const auto clip = LinkLocomotion::CanonicalPath(static_cast<const char*>(animation.animation));
    const bool running = LinkLocomotion::IsFreeCycle(clip, true) && SeasonalIdle_Speed(player->actor) > 2.f &&
                         (player->actor.bgCheckFlags & BGCHECKFLAG_GROUND);
    if (summerDin || route == "__OTR__objects/seasonal_outfits/din/adult/autumn/gLinkAdultSkel") {
        idle->ordinary[0][2] = PakLoader_GetSeasonalOpenHand(true);
        idle->ordinary[1][2] = PakLoader_GetSeasonalOpenHand(false);
    }
    if (running) {
        idle->keepAuthoredRunHands = adult;
        return;
    }
    if (clip != kFreeIdle || animation.morphWeight != 0.f ||
        !SeasonalIdle_IsFinite(animation.animLength) || !SeasonalIdle_IsFinite(animation.curFrame) ||
        !(animation.animLength > 0.f && animation.animLength <= 32767.f) ||
        !(animation.curFrame >= 0.f && animation.curFrame < animation.animLength))
        return;

    const std::string root(route.substr(7, route.rfind('/') - 7));

    constexpr size_t kFrames = 89;
    constexpr size_t kWordsPerFrame = 67;
    const auto delta = std::dynamic_pointer_cast<SOH::PlayerAnimation>(
        PlayerFlexSkin_Load(root + "/Animations/FreeIdleArms"));
    if (!delta || delta->GetPointerSize() != kFrames * kWordsPerFrame * sizeof(int16_t))
        return;
    const auto i = static_cast<size_t>(animation.curFrame * kFrames / animation.animLength);
    const auto* frame = delta->GetPointer() + (i < kFrames ? i : kFrames - 1) * kWordsPerFrame;
    for (int joint = 0; joint < SEASONAL_IDLE_ARM_COUNT; ++joint) {
        const auto j = 3 * (SEASONAL_IDLE_FIRST_ARM + joint);
        idle->rotations[joint] = { frame[j], frame[j + 1], frame[j + 2] };
    }
    idle->active = true;

    if (!adult)
        return;
    const char* limbs[] = { "Limb15", "Limb18" };
    for (int hand = 0; hand < 2; ++hand) {
        idle->rigid[hand] = SeasonalIdle_LoadDisplayList(root + "/IdleHands/" + limbs[hand]);
        // Require a rigid alternative before choosing its weighted equivalent:
        // matrix overflow can force the same draw back to the rigid list.
        if (!idle->rigid[hand])
            continue;
        idle->weighted[hand] = SeasonalIdle_LoadDisplayList(root + "/gLinkAdultSkel/Skin/IdleHands/" + limbs[hand]);
        if (!summerDin)
            SeasonalIdle_RecordMountedOpenHand(idle, root, hand);
        idle->ordinary[hand][2] = PakLoader_GetSeasonalOpenHand(hand == 0);
    }
}
