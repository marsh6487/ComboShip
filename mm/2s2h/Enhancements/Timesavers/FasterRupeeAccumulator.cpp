#include <libultraship/bridge/consolevariablebridge.h>
#include "audio/PickupSfx.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"

#define CVAR_NAME "gEnhancements.Timesavers.FasterRupeeAccumulator"
#define CVAR CVarGetInteger(CVAR_NAME, 0)

void RegisterFasterRupeeAccumulator() {
    COND_HOOK(OnGameStateUpdate, CVAR, []() {
        if (!gPlayState) {
            return;
        }

        if (RandoCapacity_InfiniteWallet() && gSaveContext.rupeeAccumulator < 0) {
            gSaveContext.rupeeAccumulator = 0;
        }

        if (gSaveContext.rupeeAccumulator == 0) {
            return;
        }

        const int before = gSaveContext.save.saveInfo.playerData.rupees;
        const int capacity = (int)CUR_CAPACITY(UPG_WALLET);
        const int pending = gSaveContext.rupeeAccumulator;
        const int magnitude = pending > 0 ? pending : -pending;
        // Preserve a readable animation, including the last few rupees.
        // The native interface owns wallet overflow and the terminal cue.
        const int step = MIN(magnitude, MAX(4, (magnitude + 11) / 12));
        if (pending > 0 && before < capacity) {
            const int amount = MIN(step, capacity - before);
            gSaveContext.rupeeAccumulator -= amount;
            gSaveContext.save.saveInfo.playerData.rupees += amount;
        } else if (pending < 0 && before > 0) {
            const int amount = MIN(step, before);
            gSaveContext.rupeeAccumulator += amount;
            gSaveContext.save.saveInfo.playerData.rupees -= amount;
        }

        // Accelerated counting can consume the final delta before the native
        // interface sees it. Share the wallet voice so its end/max cue is not lost.
        if (gSaveContext.save.saveInfo.playerData.rupees != before) {
            PickupSfx_UpdateWallet(before, gSaveContext.save.saveInfo.playerData.rupees, gSaveContext.rupeeAccumulator,
                                   capacity, gPlayState->state.frames);
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterFasterRupeeAccumulator, { CVAR_NAME });
