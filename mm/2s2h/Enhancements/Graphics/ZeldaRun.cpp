#include "global.h"
#include "BenPort.h"
#include "2s2h/resource/type/PlayerAnimation.h"
#include "mods/items/logic/adult_link_render.h"
#include "mods/extended_player.h"
#include "mods/forms/custom_forms.h"
#include "2s2h/expansions/sm64/sm64_mario.h"
#include <libultraship/bridge/consolevariablebridge.h>
extern "C" u8 WolfLinkForm_IsSelected(void);
extern "C" int ResourceMgr_OTRSigCheck(char* path);
extern "C" AnimationHeaderCommon* ResourceMgr_LoadAnimByName(const char* path);
extern "C" PlayerAnimationHeader* ResourceMgr_LoadPlayerAnimAsHeader(const char* path);

static bool ZeldaRun_Adult() {
    return AdultLink_IsActive() != 0;
}
static void* ZeldaRun_GerudoPoc14(Player* player) {
    if (!CustomForms_GerudoPoc14() || CustomForms_GerudoMovesetActive(player) ||
        player->transformation != PLAYER_FORM_HUMAN || player->meleeWeaponState != 0)
        return nullptr;
    const char* path = "__OTR__objects/forms/gerudo/object_link_boy/POC14/FreeRun";
    return ResourceMgr_LoadPlayerAnimAsHeader(path);
}
static bool ZeldaRun_Eligible(Player* player) {
    return player && gPlayState && player == GET_PLAYER(gPlayState) && player->transformation == PLAYER_FORM_HUMAN &&
           CustomForms_ActiveForm() == CUSTOM_FORM_NONE && !WolfLinkForm_IsSelected() && !Sm64Mario_ShouldHideLink();
}
static bool ZeldaRun_UsesDinGrip(const Player* player) {
    if (player->itemAction != player->heldItemAction || player->meleeWeaponState != 0)
        return false;
    return player->itemAction == PLAYER_IA_SWORD_TWO_HANDED || player->itemAction == PLAYER_IA_ROD_FIRE ||
           player->itemAction == PLAYER_IA_ROD_ICE || player->itemAction == PLAYER_IA_ROD_LIGHT ||
           (!ZeldaRun_Adult() && player->itemAction == PLAYER_IA_DEKU_STICK);
}
static void** ZeldaRun_SwordSkeleton(const Player* player) {
    return AdultLink_GetDrawSkeleton(player);
}
static bool ZeldaRun_IsLocomotionBlendTable(const Player* player, const void* destination) {
    return destination == reinterpret_cast<const void*>(ALIGN16(reinterpret_cast<uintptr_t>(player->blendTableBuffer)));
}
#include "../../../../combo/actors/ZeldaRunBridge.inc"
using PrivateLinkAnimationHeader = PlayerAnimationHeader;
static const void* LinkLocomotion_FrameData(const PrivateLinkAnimationHeader* clip) {
    return clip->segmentVoid;
}
constexpr int kLinkLocomotionUpperPivot = PLAYER_LIMB_UPPER_ROOT;
#include "../../../../combo/actors/LinkLocomotionBridge.inc"
