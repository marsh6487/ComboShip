#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/frame_interpolation.h"
#include "z64.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include "soh/Enhancements/cosmetics/CosmeticsEditor.h"
#include "../../../../combo/render/RecoveryPickupEffectPolicy.h"

extern "C" {
#include "functions.h"
#include "macros.h"
#include "variables.h"
extern PlayState* gPlayState;
}

#ifdef COMBO_BUILD
bool Combo_OotIsForeground(void);
#endif

namespace RecoveryPickupHost {
static bool IsForeground() {
#ifdef COMBO_BUILD
    return Combo_OotIsForeground();
#else
    return true;
#endif
}

static float Height(Player* player, float&) {
    return Player_GetHeight(player);
}

static Color_RGBA8 Color(RecoveryPickupEffect::Kind kind) {
    const auto& option =
        cosmeticOptions.at(kind == RecoveryPickupEffect::Kind::Heart ? "Consumable.Hearts" : "Consumable.Magic");
    return CVarGetInteger(option.changedCvar, 0) ? CVarGetColor(option.valuesCvar, option.defaultColor)
                                                 : option.defaultColor;
}
} // namespace RecoveryPickupHost

#include "../../../../combo/render/RecoveryPickupEffectRuntime.inc"

static RegisterShipInitFunc init([] {
    using namespace RecoveryPickupEffect;
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnItemReceive>([](GetItemEntry entry) {
        if (entry.modIndex != MOD_NONE)
            return;
        if (entry.itemId == ITEM_HEART)
            Start(gPlayState, Kind::Heart);
        else if ((entry.itemId == ITEM_MAGIC_SMALL || entry.itemId == ITEM_MAGIC_LARGE) &&
                 gSaveContext.magicState == MAGIC_STATE_ADD)
            Start(gPlayState, Kind::Magic);
    });
    COND_HOOK(OnPlayDrawEnd, true, [] { Draw(gPlayState); });
    COND_HOOK(OnSceneInit, true, [](int16_t) { Reset(); });
    COND_HOOK(OnPlayDestroy, true, Reset);
});
