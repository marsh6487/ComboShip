#include "global.h"
#include "2s2h/BenGui/CosmeticEditor.h"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"
#include "mods/items/logic/adult_link_render.h"
#include "../../../../combo/render/RecoveryPickupEffectPolicy.h"

#ifdef COMBO_BUILD
bool Combo_MmIsForeground(void);
#endif

namespace RecoveryPickupHost {
static bool IsForeground() {
#ifdef COMBO_BUILD
    return Combo_MmIsForeground();
#else
    return true;
#endif
}

static float Height(Player* player, float& yOffset) {
    if (AdultLink_UsesAdultItemPresentation(player)) {
        yOffset = AdultLink_GetItemPresentationYOffset();
        return AdultLink_GetItemPresentationHeight();
    }
    return Player_GetHeight(player);
}

static Color_RGBA8 Color(RecoveryPickupEffect::Kind kind) {
    const char* id = kind == RecoveryPickupEffect::Kind::Heart ? "HUD.Hearts" : "HUD.Magic";
    const auto& color = cosmeticOptions.at(id).defaultColor;
    return CosmeticEditor_GetChangedColor(color.r, color.g, color.b, color.a, id);
}
} // namespace RecoveryPickupHost

#include "../../../../combo/render/RecoveryPickupEffectRuntime.inc"

static RegisterShipInitFunc init([] {
    using namespace RecoveryPickupEffect;
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnItemGive>([](u8 item) {
        if (item == ITEM_RECOVERY_HEART)
            Start(gPlayState, Kind::Heart);
        else if ((item == ITEM_MAGIC_JAR_SMALL || item == ITEM_MAGIC_JAR_BIG) &&
                 gSaveContext.save.saveInfo.playerData.isMagicAcquired)
            Start(gPlayState, Kind::Magic);
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawWorldEnd>([] { Draw(gPlayState); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](s8, s8) { Reset(); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDestroy>(Reset);
});
