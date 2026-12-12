#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "src/overlays/actors/ovl_En_Viewer/kakariko_purah.h"
#include "src/overlays/actors/ovl_En_Viewer/waterfall_irene.h"

namespace {

void SpawnResearchers() {
    KakarikoPurah_Spawn(gPlayState);
    WaterfallIrene_Spawn(gPlayState);
}

void RegisterOverworldResearchers() {
    COND_HOOK(OnSceneSpawnActors, true, SpawnResearchers);
    COND_HOOK(AfterSceneCommands, true, [](int16_t) {
        // Empty room actor lists do not trigger OnSceneSpawnActors.
        PlayState* play = gPlayState;
        if (play != nullptr && play->roomCtx.curRoom.segment != nullptr && play->roomCtx.roomToLoad != nullptr &&
            play->numSetupActors == 0) {
            SpawnResearchers();
        }
    });
}

RegisterShipInitFunc init(RegisterOverworldResearchers);

} // namespace
