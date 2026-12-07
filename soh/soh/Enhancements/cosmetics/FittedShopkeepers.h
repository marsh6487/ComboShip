#ifndef SOH_FITTED_SHOPKEEPERS_H
#define SOH_FITTED_SHOPKEEPERS_H

#include "actors/TradingPostShopkeeper.h"

#ifdef __cplusplus
extern "C" {
#endif

const TradingPostShopkeeperModel* SOHFittedShopkeeper_Load(bool irene);
void SOHFittedShopkeeper_Release(const TradingPostShopkeeperModel* model);

#ifdef __cplusplus
}
#endif

#endif
