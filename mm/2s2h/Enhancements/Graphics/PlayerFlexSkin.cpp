#include "global.h"
#include "2s2h/resource/type/PlayerAnimation.h"
#include "mods/forms/custom_forms.h"
#include "BenPort.h"
#include "2s2h/resource/type/Array.h"
#include "2s2h/resource/type/Skeleton.h"
#include "mods/pak_loader/pak_loader.h"
#include <fast/resource/type/DisplayList.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>
extern "C" bool ResourceMgr_IsAltAssetsEnabled();
extern "C" int ResourceMgr_OTRSigCheck(char* path);
extern "C" uint8_t ResourceMgr_FileExists(const char* path);
extern "C" uint8_t ResourceMgr_FileAltExists(const char* path);

static std::shared_ptr<Ship::IResource> PlayerFlexSkin_Load(const std::string& path, bool exact = false) {
    auto context = Ship::Context::GetRawInstance();
    auto manager = context ? context->GetResourceManager() : nullptr;
    auto archive = manager ? manager->GetArchiveManager() : nullptr;
    if (!archive || (!archive->HasFile(path) && !archive->HasFile(path + ".meta") &&
                     !(!exact && manager->IsAltAssetsEnabled() && !path.starts_with("alt/") &&
                       (archive->HasFile("alt/" + path) || archive->HasFile("alt/" + path + ".meta")))))
        return nullptr;
    return manager->LoadResource(path, exact);
}
static bool PlayerFlexSkin_SpringHostEligible(const Player& player) {
    return !(player.stateFlags1 & PLAYER_STATE1_100000);
}

static s16 PlayerFlexSkin_SpringScene(const PlayState& play) {
    return play.sceneId;
}

#include "../../../../combo/actors/PlayerFlexSkinBridge.inc"

extern "C" const void* PlayerFlexSkin_GetPlan(void** skeleton, s32 matrixCount) {
    if (const void* plan = PlayerSkinFindPlan(skeleton, matrixCount)) {
        return plan;
    }
    if (!ResourceMgr_IsAltAssetsEnabled()) {
        return nullptr;
    }
    // Adult Link draws its own archive model over the Human animation and does
    // not register that skeleton with SkeletonPatcher. Require the exact
    // alternate rig and companions before substituting any weighted limbs.
    return PlayerSkinResolve(skeleton, matrixCount, "alt/objects/object_link_boy/gLinkAdultSkel");
}

static bool PlayerFlexSkin_SeasonalIdleHostEligible(const Player& player) {
    return player.transformation == PLAYER_FORM_HUMAN && !(player.stateFlags1 & PLAYER_STATE1_100000) &&
           CustomForms_ActiveForm() == CUSTOM_FORM_NONE;
}
#include "../../../../combo/actors/SeasonalIdleBridge.inc"
#include "../../../../combo/actors/SeasonalRootBridge.inc"
