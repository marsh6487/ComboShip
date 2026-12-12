#include "global.h"
#include "soh/ResourceManagerHelpers.h"
#include "soh/resource/type/PlayerAnimation.h"
#include "mods/transformation_masks/transformation_masks.h"
#include "expansions/sm64/sm64_mario.h"
#include <libultraship/bridge/consolevariablebridge.h>

static bool ZeldaRun_Adult() {
    return LINK_AGE_IN_YEARS == YEARS_ADULT;
}
static bool ZeldaRun_Eligible(Player* player) {
    // Wolf shares the transformation state machine. Its renderer can stay selected after the form ends.
    return player && gPlayState && player == GET_PLAYER(gPlayState) && !TransformMasks_IsTransformedAny() &&
           !Sm64Mario_ShouldHideLink();
}
static bool ZeldaRun_UsesDinGrip(const Player* player) {
    if (player->itemAction != player->heldItemAction || player->meleeWeaponState != 0)
        return false;
    return player->itemAction == (ZeldaRun_Adult() ? PLAYER_IA_SWORD_BIGGORON : PLAYER_IA_DEKU_STICK);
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
