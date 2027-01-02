#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"
#include "hud/HudLayoutNative.h"

extern "C" {
#include "functions.h"
#include "macros.h"
#include "mods/extended_inventory.h"
#include "variables.h"
}

#ifdef COMBO_BUILD
bool Combo_MmIsForeground(void);
#endif

namespace {
namespace CurrentSeasonHudHost {
constexpr char kWindowName[] = "MM Current Season Graphic";

uint32_t sSceneSerial = 0;

uint32_t SceneSerial() {
    return sSceneSerial;
}

int SceneId(const PlayState* play) {
    return play->sceneId;
}

bool IsEditing() {
    return MmHudLayout_IsEditing();
}

bool IsForeground() {
#ifdef COMBO_BUILD
    return Combo_MmIsForeground();
#else
    return true;
#endif
}
} // namespace CurrentSeasonHudHost
} // namespace

#include "hud/CurrentSeasonHudWindow.inc"

static RegisterShipInitFunc currentSeasonHudInit([] {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>(
        [](s8, s8) { ++CurrentSeasonHudHost::sSceneSerial; });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawWorldEnd>(EnsureCurrentSeasonHud);
});
