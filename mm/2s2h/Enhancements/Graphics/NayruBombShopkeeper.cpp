#include "2s2h/resource/type/Animation.h"
#include "2s2h/resource/type/Skeleton.h"
#include <fast/resource/type/DisplayList.h>
#include <fast/resource/type/Texture.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <exception>
#include <new>
#include <string_view>

namespace {

constexpr char kStockSkeleton[] = "objects/object_rsn/gBombShopkeeperSkel";
constexpr char kPrivateRoot[] = "alt/objects/object_rsn/NayruShopkeeper/";
constexpr char kBlinkingSkeleton[] = "alt/objects/object_rsn/NayruShopkeeper/Blink/Skel";
constexpr char kPrivateWalk[] = "alt/objects/object_rsn/NayruShopkeeper/Blink/Animations/Walk";
constexpr size_t kNativeLimbCount = 15;
constexpr size_t kAtlasDimension = 2048;
constexpr size_t kWalkFrameCount = 30;
using WalkResource = std::shared_ptr<SOH::Animation>;

bool MatchesNativeLayout(const std::shared_ptr<SOH::Skeleton>& rig) {
    return rig && rig->type == SOH::SkeletonType::Flex && rig->limbType == SOH::LimbType::Standard &&
           rig->limbCount == kNativeLimbCount && rig->dListCount == kNativeLimbCount &&
           rig->limbTable.size() == kNativeLimbCount && rig->skeletonHeaderSegments.size() == kNativeLimbCount;
}

bool HasBlinkingAtlases(Ship::ResourceManager& manager) {
    for (const char* suffix :
         { "Blink/Textures/Diffuse", "Blink/Textures/DiffuseHalf", "Blink/Textures/DiffuseClosed" }) {
        const auto texture =
            std::dynamic_pointer_cast<Fast::Texture>(manager.LoadResource(std::string(kPrivateRoot) + suffix, true));
        if (!texture || texture->Type != Fast::TextureType::RGBA32bpp || texture->Width != kAtlasDimension ||
            texture->Height != kAtlasDimension || texture->Flags != TEX_FLAG_LOAD_AS_RAW ||
            texture->HByteScale != 4.0f || texture->VPixelScale != 4.0f || !texture->ImageData ||
            texture->GetPointerSize() != kAtlasDimension * kAtlasDimension * 4) {
            return false;
        }
    }
    return true;
}

bool MatchesWalkLayout(const WalkResource& walk) {
    if (!walk || walk->type != SOH::AnimationType::Normal || walk->rotationIndices.size() != kNativeLimbCount + 1) {
        return false;
    }

    const auto& header = walk->animationData.animationHeader;
    const size_t values = walk->rotationValues.size();
    if (header.common.frameCount != kWalkFrameCount || header.staticIndexMax > values ||
        header.frameData != reinterpret_cast<const int16_t*>(walk->rotationValues.data()) ||
        header.jointIndices != reinterpret_cast<const SOH::JointIndex*>(walk->rotationIndices.data())) {
        return false;
    }
    for (const auto& joint : walk->rotationIndices) {
        for (size_t index : { joint.x, joint.y, joint.z }) {
            const size_t span = index < header.staticIndexMax ? 1 : kWalkFrameCount;
            if (index + span > values) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

extern "C" FlexSkeletonHeader* EnSob1_LoadNayruSkeleton(const char* path) {
    auto manager = Ship::Context::GetRawInstance()->GetResourceManager();
    const bool blinking = std::string_view(path) == kBlinkingSkeleton;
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
        const std::string meshPath = std::string(kPrivateRoot) + (blinking ? "Blink/Body/Limb" : "Body/Limb") + suffix;
        if (limb->dListPtr != "__OTR__" + meshPath ||
            !std::dynamic_pointer_cast<Fast::DisplayList>(manager->LoadResource(meshPath, true))) {
            return nullptr;
        }
    }

    if (blinking && !HasBlinkingAtlases(*manager)) {
        return nullptr;
    }
    return reinterpret_cast<FlexSkeletonHeader*>(candidate->GetPointer());
}

extern "C" SOH::AnimationHeader* EnSob1_LoadNayruWalk(void** owner) {
    *owner = nullptr;
    try {
        auto manager = Ship::Context::GetRawInstance()->GetResourceManager();
        if (!manager->IsAltAssetsEnabled()) {
            return nullptr;
        }

        const auto walk = std::dynamic_pointer_cast<SOH::Animation>(manager->LoadResource(kPrivateWalk, true));
        if (!MatchesWalkLayout(walk)) {
            return nullptr;
        }

        // SkelAnime keeps the header's raw pointer. Retain its owner until the actor is destroyed.
        *owner = new (std::nothrow) WalkResource(walk);
        return *owner != nullptr ? &walk->animationData.animationHeader : nullptr;
    } catch (const std::exception&) {
        // An incomplete optional archive can fail during import, before layout validation.
        return nullptr;
    }
}

extern "C" void EnSob1_ReleaseNayruWalk(void* owner) {
    delete static_cast<WalkResource*>(owner);
}
