#ifndef MM_TRADING_POST_SHOPKEEPER_H
#define MM_TRADING_POST_SHOPKEEPER_H

#include "actors/TradingPostShopkeeper.h"

#ifdef __cplusplus
extern "C" {
#endif

const TradingPostShopkeeperModel* TradingPostShopkeeper_LoadModel(bool partTimer);
void TradingPostShopkeeper_ReleaseModel(const TradingPostShopkeeperModel* model);

#ifdef __cplusplus
}
#endif

#endif
