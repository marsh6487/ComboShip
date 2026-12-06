#include "FittedShopkeepers.h"
#include "soh/resource/type/Array.h"
#include "soh/resource/type/Skeleton.h"
#include <ship/resource/CrossRMRegistry.h>
#include "actors/TradingPostShopkeeper.inc"

namespace {
std::shared_ptr<Ship::ResourceManager> OoTResourceManager() {
#ifdef COMBO_BUILD
    return Ship::CrossRMRegistry::Get("oot");
#else
    const auto context = Ship::Context::GetRawInstance();
    return context ? context->GetResourceManager() : nullptr;
#endif
}
} // namespace

extern "C" const TradingPostShopkeeperModel* SOHFittedShopkeeper_Load(bool irene) {
    const auto* model = LoadTradingPostShopkeeper(OoTResourceManager(), irene, false);
    if (model != nullptr && model->idle.samples == nullptr) {
        ReleaseTradingPostShopkeeper(model);
        return nullptr;
    }
    return model;
}

extern "C" void SOHFittedShopkeeper_Release(const TradingPostShopkeeperModel* model) {
    ReleaseTradingPostShopkeeper(model);
}
