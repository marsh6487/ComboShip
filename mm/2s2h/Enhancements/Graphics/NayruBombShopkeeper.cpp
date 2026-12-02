#include "2s2h/resource/type/Skeleton.h"
#include <fast/resource/type/DisplayList.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>

namespace {

constexpr char kStockSkeleton[] = "objects/object_rsn/gBombShopkeeperSkel";
constexpr char kPrivateRoot[] = "alt/objects/object_rsn/NayruShopkeeper/";
constexpr size_t kNativeLimbCount = 15;

bool MatchesNativeLayout(const std::shared_ptr<SOH::Skeleton>& rig) {
    return rig && rig->type == SOH::SkeletonType::Flex && rig->limbType == SOH::LimbType::Standard &&
           rig->limbCount == kNativeLimbCount && rig->dListCount == kNativeLimbCount &&
           rig->limbTable.size() == kNativeLimbCount && rig->skeletonHeaderSegments.size() == kNativeLimbCount;
}

} // namespace

extern "C" FlexSkeletonHeader* EnSob1_LoadNayruSkeleton(const char* path) {
    auto manager = Ship::Context::GetRawInstance()->GetResourceManager();
    auto candidate = std::dynamic_pointer_cast<SOH::Skeleton>(manager->LoadResource(path, true));
    auto stock = std::dynamic_pointer_cast<SOH::Skeleton>(manager->LoadResource(kStockSkeleton, true));
    if (!MatchesNativeLayout(candidate) || !MatchesNativeLayout(stock)) {
        return nullptr;
    }

    // The native left-hand prop and head callback depend on the exact stock
    // limb transforms. The stock header can resolve alternate limb pointers.
    for (size_t i = 0; i < kNativeLimbCount; i++) {
        auto limb = std::dynamic_pointer_cast<SOH::SkeletonLimb>(manager->LoadResource(candidate->limbTable[i], true));
        auto original = std::dynamic_pointer_cast<SOH::SkeletonLimb>(manager->LoadResource(stock->limbTable[i], true));
        if (!limb || !original || limb->limbType != SOH::LimbType::Standard ||
            original->limbType != SOH::LimbType::Standard ||
            candidate->skeletonHeaderSegments[i] != limb->GetRawPointer() || limb->childIndex != original->childIndex ||
            limb->siblingIndex != original->siblingIndex || limb->transX != original->transX ||
            limb->transY != original->transY || limb->transZ != original->transZ) {
            return nullptr;
        }

        const std::string suffix = (i < 10 ? "0" : "") + std::to_string(i);
        const std::string meshPath = std::string(kPrivateRoot) + "Body/Limb" + suffix;
        if (limb->dListPtr != "__OTR__" + meshPath ||
            !std::dynamic_pointer_cast<Fast::DisplayList>(manager->LoadResource(meshPath, true))) {
            return nullptr;
        }
    }

    return reinterpret_cast<FlexSkeletonHeader*>(candidate->GetPointer());
}
