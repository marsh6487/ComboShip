#include <libultraship/bridge/consolevariablebridge.h>
#include "audio/PickupSfx.h"

#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"

extern "C" {
#include "z64.h"
#include "z64save.h"
#include "macros.h"
#include "variables.h"
extern PlayState* gPlayState;
extern SaveContext gSaveContext;
}

void RegisterFasterRupeeAccumulator() {
    COND_HOOK(OnInterfaceUpdate, CVarGetInteger(CVAR_ENHANCEMENT("FasterRupeeAccumulator"), 0), []() {
        if (gSaveContext.rupeeAccumulator == 0) {
            return;
        }

        const int before = gSaveContext.rupees;
        const int capacity = OotWallet_PlayCapacity();
        const int pending = gSaveContext.rupeeAccumulator;
        const int magnitude = pending > 0 ? pending : -pending;
        // Preserve a readable animation, including the last few rupees.
        // The native interface owns wallet overflow and the terminal cue.
        const int step = MIN(magnitude, MAX(4, (magnitude + 11) / 12));
        if (pending > 0 && before < capacity) {
            const int amount = MIN(step, capacity - before);
            gSaveContext.rupeeAccumulator -= amount;
            gSaveContext.rupees += amount;
        } else if (pending < 0 && before > 0) {
            const int amount = MIN(step, before);
            gSaveContext.rupeeAccumulator += amount;
            gSaveContext.rupees -= amount;
        }

        // Accelerated counting can consume the final delta before the native
        // interface sees it. Share the wallet voice so its end/max cue is not lost.
        if (gSaveContext.rupees != before) {
            PickupSfx_UpdateWallet(before, gSaveContext.rupees, gSaveContext.rupeeAccumulator, OotWallet_PlayCapacity(),
                                   gPlayState ? gPlayState->state.frames : UINT32_MAX);
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterFasterRupeeAccumulator, { CVAR_ENHANCEMENT("FasterRupeeAccumulator") });
