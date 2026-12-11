#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"

extern "C" {
#include "functions.h"
#include "macros.h"
#include "mods/extended_inventory.h"
#include "variables.h"
extern PlayState* gPlayState;
}

#ifdef COMBO_BUILD
bool Combo_OotIsForeground(void);
#endif

namespace {
namespace CurrentSeasonHudHost {
constexpr char kWindowName[] = "OoT Current Season Graphic";

bool IsForeground() {
#ifdef COMBO_BUILD
    return Combo_OotIsForeground();
#else
    return true;
#endif
}
} // namespace CurrentSeasonHudHost
} // namespace

#include "hud/CurrentSeasonHudWindow.inc"

static RegisterShipInitFunc currentSeasonHudInit([] {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawEnd>(EnsureCurrentSeasonHud);
});
