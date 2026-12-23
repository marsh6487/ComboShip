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
        // Gaining rupees
        if (gSaveContext.rupeeAccumulator > 0) {
            // Wallet is full
            if (gSaveContext.rupees >= OotWallet_PlayCapacity()) {
                return;
            }

            if (gSaveContext.rupeeAccumulator >= 10 && gSaveContext.rupees + 10 < OotWallet_PlayCapacity()) {
                gSaveContext.rupeeAccumulator -= 10;
                gSaveContext.rupees += 10;
            }
            // Losing rupees
        } else if (gSaveContext.rupeeAccumulator < 0) {
            // No rupees to lose
            if (gSaveContext.rupees == 0) {
                return;
            }

            if (gSaveContext.rupeeAccumulator <= -10 && gSaveContext.rupees > 10) {
                gSaveContext.rupeeAccumulator += 10;
                gSaveContext.rupees -= 10;
            }
        }

        // Accelerated counting can consume the final delta before the native
        // interface sees it. Share the wallet voice so its end/max cue is not lost.
        if (gSaveContext.rupees != before) {
            PickupSfx_UpdateWallet(before, gSaveContext.rupees, gSaveContext.rupeeAccumulator,
                                   OotWallet_PlayCapacity());
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterFasterRupeeAccumulator, { CVAR_ENHANCEMENT("FasterRupeeAccumulator") });
