#pragma once

#include "../../combo/audio/PickupSfx.h"
#ifdef COMBO_BUILD
#include <cassert>

static unsigned sWalletPaymentSounds;
bool PickupSfx_UpdateWallet(int before, int after, int remaining, int capacity,
                            uint32_t frame) {
  (void)frame;
  assert(after < before && remaining == 0 && capacity == 0);
  ++sWalletPaymentSounds;
  return true;
}
#endif
