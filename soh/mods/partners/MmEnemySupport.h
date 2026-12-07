#pragma once

#include "Partners.h"
#include "functions.h"
#include "mods/transformation_masks/assets/mm_asset_loader.h"

#ifdef __cplusplus
extern "C" {
#endif
int NativeMmBadBat_Register(void);
int NativeMmBadBat_Id(void);
int NativeMmBoe_Register(void);
int NativeMmBoe_Id(void);
#ifdef __cplusplus
}
#endif

static inline void MmEnemy_PlaySound(Actor* actor, u16 mmSound, u16 ootSound) {
    if (!MmSfx_PlayAtPos(mmSound, &actor->projectedPos)) {
        Audio_PlayActorSound2(actor, ootSound);
    }
}
