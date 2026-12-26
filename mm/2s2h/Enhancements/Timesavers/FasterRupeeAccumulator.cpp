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
        s16 capacity = (s16)CUR_CAPACITY(UPG_WALLET);
        s16 step = capacity / 50;

        // Gaining rupees - add extra per frame on top of vanilla's 1/frame
        if (gSaveContext.rupeeAccumulator > 0) {
            s16 amount = MIN(step, MIN(gSaveContext.rupeeAccumulator,
                                       (s16)(capacity - gSaveContext.save.saveInfo.playerData.rupees)));
            if (amount > 0) {
                gSaveContext.rupeeAccumulator -= amount;
                gSaveContext.save.saveInfo.playerData.rupees += amount;
            }
            // Losing rupees - add extra per frame on top of vanilla's handling
        } else {
            s16 amount =
                MIN(step, MIN((s16)(-gSaveContext.rupeeAccumulator), gSaveContext.save.saveInfo.playerData.rupees));
            if (amount > 0) {
                gSaveContext.rupeeAccumulator += amount;
                gSaveContext.save.saveInfo.playerData.rupees -= amount;
            }
        }

        // Accelerated counting can consume the final delta before the native
        // interface sees it. Share the wallet voice so its end/max cue is not lost.
        if (gSaveContext.save.saveInfo.playerData.rupees != before) {
            PickupSfx_UpdateWallet(before, gSaveContext.save.saveInfo.playerData.rupees, gSaveContext.rupeeAccumulator,
                                   capacity);
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterFasterRupeeAccumulator, { CVAR_NAME });
