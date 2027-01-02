#include "global.h"
#include "mods/pak_loader/pak_loader.h"
#include "mods/o2r_loader/o2r_loader.h"
#include <cstring>
#include "soh/ResourceManagerHelpers.h"
#include "soh/resource/type/PlayerAnimation.h"
#include "mods/transformation_masks/transformation_masks.h"
#include "expansions/sm64/sm64_mario.h"
#include <libultraship/bridge/consolevariablebridge.h>

static bool ZeldaRun_Adult() {
    return LINK_AGE_IN_YEARS == YEARS_ADULT;
}
static void* ZeldaRun_GerudoPoc14(Player* player) {
    const char* form = O2rLoader_GetForcedName();
    if (!form || std::strcmp(form, "gerudo") != 0 || GerudoMhr_ForcesFighter(player) || player->meleeWeaponState != 0)
        return nullptr;
    const char* path = ZeldaRun_Adult() ? "__OTR__objects/forms/gerudo/object_link_boy/POC14/FreeRun"
                                        : "__OTR__objects/forms/gerudo/object_link_child/POC14/FreeRun";
    return ResourceMgr_FileExists(path + 7) ? ResourceMgr_LoadPlayerAnimAsHeader(path) : nullptr;
}
static bool ZeldaRun_Eligible(Player* player) {
    // Wolf shares the transformation state machine. Its renderer can stay selected after the form ends.
    return player && gPlayState && player == GET_PLAYER(gPlayState) && !TransformMasks_IsTransformedAny() &&
           !Sm64Mario_ShouldHideLink();
}
static bool ZeldaRun_UsesDinGrip(const Player* player) {
    if (player->itemAction != player->heldItemAction || player->meleeWeaponState != 0)
        return false;
    return player->itemAction == PLAYER_IA_SWORD_BIGGORON || player->itemAction == PLAYER_IA_ROD_FIRE ||
           player->itemAction == PLAYER_IA_ROD_ICE || player->itemAction == PLAYER_IA_ROD_LIGHT ||
           (!ZeldaRun_Adult() && player->itemAction == PLAYER_IA_DEKU_STICK);
}
static void** ZeldaRun_SwordSkeleton(const Player* player) {
    return PakLoader_GetDrawSkeleton(player);
}
static bool ZeldaRun_IsLocomotionBlendTable(const Player* player, const void* destination) {
    return destination == reinterpret_cast<const void*>(ALIGN16(reinterpret_cast<uintptr_t>(player->blendTable)));
}
#include "../../../../combo/actors/ZeldaRunBridge.inc"
using PrivateLinkAnimationHeader = LinkAnimationHeader;
static const void* LinkLocomotion_FrameData(const PrivateLinkAnimationHeader* clip) {
    return clip->segment;
}
constexpr int kLinkLocomotionUpperPivot = PLAYER_LIMB_UPPER;
#include "../../../../combo/actors/LinkLocomotionBridge.inc"
