#pragma once

#define ZFG_WALLET_MODE_CVAR "gRandoSettings.ZfgWalletMode"
#define ZFG_WALLET_SHUFFLED 0
#define ZFG_WALLET_INSTANT 1
#define ZFG_WALLET_MAX_CAPACITY 9999

static inline int ZfgWallet_IsInstant(int enabled, unsigned mode) {
    return enabled && mode == ZFG_WALLET_INSTANT;
}

static inline int ZfgWallet_IsShuffled(int enabled, unsigned mode) {
    return enabled && !ZfgWallet_IsInstant(enabled, mode);
}
