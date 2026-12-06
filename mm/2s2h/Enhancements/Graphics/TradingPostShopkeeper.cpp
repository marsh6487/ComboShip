#include "TradingPostShopkeeper.h"
#include "2s2h/resource/type/Array.h"
#include "2s2h/resource/type/Skeleton.h"
#include "actors/TradingPostShopkeeper.inc"

extern "C" const TradingPostShopkeeperModel* TradingPostShopkeeper_LoadModel(bool partTimer) {
    const auto context = Ship::Context::GetRawInstance();
    return LoadTradingPostShopkeeper(context ? context->GetResourceManager() : nullptr, partTimer, true);
}

extern "C" void TradingPostShopkeeper_ReleaseModel(const TradingPostShopkeeperModel* model) {
    ReleaseTradingPostShopkeeper(model);
}
