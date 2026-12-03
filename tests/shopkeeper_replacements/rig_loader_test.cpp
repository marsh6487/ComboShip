#include "2s2h/resource/importer/AnimationFactory.h"
#include "2s2h/resource/importer/SkeletonFactory.h"
#include "2s2h/resource/type/Animation.h"
#include "2s2h/resource/type/Skeleton.h"
#include "soh/tests/test_require.h"
#include <fast/resource/type/DisplayList.h>
#include <fast/resource/type/Texture.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/utils/binarytools/BinaryWriter.h>

#include <map>
#include <stdexcept>

namespace {

constexpr char kStockRig[] = "objects/object_rsn/gBombShopkeeperSkel";
constexpr char kPrivateRoot[] = "alt/objects/object_rsn/NayruShopkeeper/";
const std::string kPrivateRig = std::string(kPrivateRoot) + "Skel";
const std::string kBlinkingRig = std::string(kPrivateRoot) + "Blink/Skel";
const std::string kWalk = std::string(kPrivateRoot) + "Blink/Animations/Walk";
constexpr uint32_t kLimbCount = 15;
constexpr uint32_t kHead = 14;

std::map<std::string, std::shared_ptr<Ship::IResource>> resources;
bool altAssets = true;
bool corruptWalk = false;

std::string LimbPath(bool isPrivate, uint32_t index, bool blinking = false) {
    const std::string prefix = isPrivate ? std::string(kPrivateRoot) + (blinking ? "Blink/Rig/Limb" : "Rig/Limb")
                                         : "objects/object_rsn/StockLimb";
    return prefix + std::to_string(index);
}

std::string MeshPath(uint32_t index, bool blinking = false) {
    return std::string(kPrivateRoot) + (blinking ? "Blink/Body/Limb" : "Body/Limb") +
           (index < 10 ? "0" : "") + std::to_string(index);
}

std::shared_ptr<SOH::SkeletonLimb> MakeLimb(const std::string& path, uint32_t index, bool blinking = false) {
    auto metadata = std::make_shared<Ship::ResourceInitData>();
    metadata->Path = path;
    auto limb = std::make_shared<SOH::SkeletonLimb>(metadata);
    limb->limbType = SOH::LimbType::Standard;
    limb->childIndex = index + 1 < kLimbCount ? index + 1 : LIMB_DONE;
    limb->siblingIndex = LIMB_DONE;
    limb->transX = 3 * index;
    limb->transY = -6 - static_cast<int16_t>(index);
    limb->transZ = 9;
    limb->dListPtr = "__OTR__" + MeshPath(index, blinking);
    limb->limbData.standardLimb = {
        { limb->transX, limb->transY, limb->transZ }, limb->childIndex, limb->siblingIndex,
        reinterpret_cast<Gfx*>(limb->dListPtr.data())
    };
    resources[path] = limb;
    return limb;
}

std::shared_ptr<SOH::Skeleton> MakeRig(bool isPrivate, bool blinking = false) {
    Ship::BinaryWriter writer;
    writer.SetEndianness(Ship::Endianness::Little);
    writer.Write(static_cast<int8_t>(SOH::SkeletonType::Flex));
    writer.Write(static_cast<int8_t>(SOH::LimbType::Standard));
    writer.Write(kLimbCount);
    writer.Write(kLimbCount);
    writer.Write(static_cast<int8_t>(SOH::LimbType::Standard));
    writer.Write(kLimbCount);
    for (uint32_t i = 0; i < kLimbCount; ++i) {
        writer.Write(LimbPath(isPrivate, i, blinking));
    }

    auto reader = std::make_shared<Ship::BinaryReader>(writer.GetStream());
    reader->SetEndianness(Ship::Endianness::Little);
    reader->Seek(0, Ship::SeekOffsetType::Start);
    auto file = std::make_shared<Ship::File>();
    file->Reader = reader;
    auto metadata = std::make_shared<Ship::ResourceInitData>();
    metadata->Path = blinking ? kBlinkingRig : isPrivate ? kPrivateRig : kStockRig;
    metadata->Format = RESOURCE_FORMAT_BINARY;
    SOH::ResourceFactoryBinarySkeletonV0 factory;
    auto rig = std::dynamic_pointer_cast<SOH::Skeleton>(factory.ReadResource(file, metadata));
    REQUIRE(rig && reader->GetBaseAddress() == writer.GetLength());
    resources[metadata->Path] = rig;
    return rig;
}

void MakeMesh(const std::string& path) {
    auto metadata = std::make_shared<Ship::ResourceInitData>();
    metadata->Path = path;
    auto mesh = std::make_shared<Fast::DisplayList>(metadata);
    mesh->Instructions.resize(1);
    gSPEndDisplayList(mesh->Instructions.data());
    resources[path] = mesh;
}

std::shared_ptr<Fast::Texture> MakeAtlas(const char* suffix) {
    const std::string path = std::string(kPrivateRoot) + "Blink/Textures/" + suffix;
    auto texture = std::make_shared<Fast::Texture>();
    texture->Type = Fast::TextureType::RGBA32bpp;
    texture->Width = texture->Height = 2048;
    texture->Flags = TEX_FLAG_LOAD_AS_RAW;
    texture->HByteScale = texture->VPixelScale = 4.0f;
    texture->ImageDataSize = 2048 * 2048 * 4;
    texture->ImageData = new uint8_t[texture->ImageDataSize];
    resources[path] = texture;
    return texture;
}

std::shared_ptr<SOH::Animation> MakeWalk(uint16_t frames, uint32_t jointRows, uint16_t finalIndex) {
    Ship::BinaryWriter writer;
    writer.SetEndianness(Ship::Endianness::Little);
    writer.Write(static_cast<uint32_t>(SOH::AnimationType::Normal));
    writer.Write(frames);
    writer.Write(uint32_t{ 31 });
    for (uint16_t word = 0; word < 31; ++word) {
        writer.Write(word);
    }
    writer.Write(jointRows);
    for (uint32_t joint = 0; joint < jointRows; ++joint) {
        writer.Write(static_cast<uint16_t>(joint + 1 == jointRows ? finalIndex : 1));
        writer.Write(uint16_t{ 0 });
        writer.Write(uint16_t{ 0 });
    }
    writer.Write(uint16_t{ 1 });

    auto reader = std::make_shared<Ship::BinaryReader>(writer.GetStream());
    reader->SetEndianness(Ship::Endianness::Little);
    reader->Seek(0, Ship::SeekOffsetType::Start);
    auto file = std::make_shared<Ship::File>();
    file->Reader = reader;
    auto metadata = std::make_shared<Ship::ResourceInitData>();
    metadata->Path = kWalk;
    metadata->Format = RESOURCE_FORMAT_BINARY;
    SOH::ResourceFactoryBinaryAnimationV0 factory;
    auto walk = std::dynamic_pointer_cast<SOH::Animation>(factory.ReadResource(file, metadata));
    REQUIRE(walk && reader->GetBaseAddress() == writer.GetLength());
    resources[kWalk] = walk;
    return walk;
}

} // namespace

namespace Ship {

Context* Context::GetRawInstance() {
    static Context context;
    return &context;
}

std::shared_ptr<ResourceManager> Context::GetResourceManager() const {
    static auto manager = std::make_shared<ResourceManager>();
    return manager;
}

std::shared_ptr<IResource> ResourceManager::LoadResource(const std::string& path, bool loadExact) {
    REQUIRE(loadExact);
    if (path == kWalk && corruptWalk) {
        throw std::runtime_error("truncated animation resource");
    }
    return LoadResourceProcess(path, loadExact);
}

bool ResourceManager::IsAltAssetsEnabled() {
    return altAssets;
}

std::shared_ptr<IResource> ResourceManager::LoadResourceProcess(const std::string& path, bool loadExact) {
    // The outer loader asks for exact resources. The host skeleton factory
    // also makes nested lookups, which can see Alternate Assets.
    if (!loadExact && !path.starts_with(IResource::gAltAssetPrefix)) {
        const auto alt = resources.find(IResource::gAltAssetPrefix + path);
        if (alt != resources.end()) {
            return alt->second;
        }
    }
    const auto found = resources.find(path);
    return found != resources.end() ? found->second : nullptr;
}

} // namespace Ship

extern "C" FlexSkeletonHeader* EnSob1_LoadNayruSkeleton(const char* path);
extern "C" SOH::AnimationHeader* EnSob1_LoadNayruWalk(void** owner);
extern "C" void EnSob1_ReleaseNayruWalk(void* owner);

int main() {
    const auto select = [] { return EnSob1_LoadNayruSkeleton(kPrivateRig.c_str()); };
    REQUIRE(select() == nullptr);
    for (uint32_t i = 0; i < kLimbCount; ++i) {
        MakeLimb(LimbPath(false, i), i);
        MakeLimb(LimbPath(true, i), i);
        MakeMesh(MeshPath(i));
    }
    const auto privateRig = MakeRig(true);
    REQUIRE(select() == nullptr);
    MakeRig(false);
    REQUIRE(select() == privateRig->GetRawPointer());

    const std::string firstMesh = MeshPath(0);
    const auto mesh = resources.at(firstMesh);
    resources.erase(firstMesh);
    REQUIRE(select() == nullptr);
    resources[firstMesh] = privateRig;
    REQUIRE(select() == nullptr);
    resources[firstMesh] = mesh;

    const auto privateLimb = std::static_pointer_cast<SOH::SkeletonLimb>(resources.at(LimbPath(true, 0)));
    auto& nativeLimb = privateLimb->limbData.standardLimb;
    nativeLimb.jointPos.x = ++privateLimb->transX;
    REQUIRE(select() == nullptr);
    nativeLimb.jointPos.x = --privateLimb->transX;
    nativeLimb.child = privateLimb->childIndex = LIMB_DONE;
    REQUIRE(select() == nullptr);
    nativeLimb.child = privateLimb->childIndex = 1;
    const std::string firstStock = LimbPath(false, 0);
    privateRig->skeletonHeaderSegments[0] = resources.at(firstStock)->GetRawPointer();
    REQUIRE(select() == nullptr);
    privateRig->skeletonHeaderSegments[0] = privateLimb->GetRawPointer();
    --privateRig->dListCount;
    REQUIRE(select() == nullptr);
    ++privateRig->dListCount;
    REQUIRE(select() == privateRig->GetRawPointer());

    // Reimport the stock header with a different alternate limb. Even the
    // exact stock header can carry that alternate child pointer.
    const auto alternateStock = MakeLimb("alt/" + firstStock, 0);
    alternateStock->limbData.standardLimb.jointPos.y = ++alternateStock->transY;
    const auto stockRig = MakeRig(false);
    REQUIRE(stockRig->skeletonHeaderSegments[0] == alternateStock->GetRawPointer());
    REQUIRE(stockRig->skeletonHeaderSegments[0] != resources.at(firstStock)->GetRawPointer());
    REQUIRE(select() == privateRig->GetRawPointer());

    // The optional blink rig matches the stock transforms and has its own
    // mesh streams and three atlases. Earlier copy mounts cannot mix them.
    const auto selectBlinking = [] { return EnSob1_LoadNayruSkeleton(kBlinkingRig.c_str()); };
    for (uint32_t i = 0; i < kLimbCount; ++i) {
        MakeLimb(LimbPath(true, i, true), i, true);
        if (i != kHead) {
            MakeMesh(MeshPath(i, true));
        }
    }
    const auto blinkRig = MakeRig(true, true);
    REQUIRE(selectBlinking() == nullptr);
    MakeMesh(MeshPath(kHead, true));
    REQUIRE(selectBlinking() == nullptr);
    MakeAtlas("Diffuse");
    MakeAtlas("DiffuseHalf");
    REQUIRE(selectBlinking() == nullptr);
    const auto closed = MakeAtlas("DiffuseClosed");
    REQUIRE(selectBlinking() == blinkRig->GetRawPointer());
    closed->HByteScale = 1.0f;
    REQUIRE(selectBlinking() == nullptr);
    REQUIRE(select() == privateRig->GetRawPointer());
    closed->HByteScale = 4.0f;
    const auto blinkHead = std::static_pointer_cast<SOH::SkeletonLimb>(resources.at(LimbPath(true, kHead, true)));
    blinkHead->dListPtr = "__OTR__" + MeshPath(kHead);
    REQUIRE(selectBlinking() == nullptr);

    void* owner = nullptr;
    REQUIRE(EnSob1_LoadNayruWalk(&owner) == nullptr && owner == nullptr);
    resources[kWalk] = blinkRig;
    REQUIRE(EnSob1_LoadNayruWalk(&owner) == nullptr && owner == nullptr);
    MakeWalk(29, 16, 1);
    REQUIRE(EnSob1_LoadNayruWalk(&owner) == nullptr && owner == nullptr);
    MakeWalk(30, 15, 1);
    REQUIRE(EnSob1_LoadNayruWalk(&owner) == nullptr && owner == nullptr);
    MakeWalk(30, 16, 2);
    REQUIRE(EnSob1_LoadNayruWalk(&owner) == nullptr && owner == nullptr);
    auto walk = MakeWalk(30, 16, 1);
    walk->animationData.animationHeader.staticIndexMax = 32;
    REQUIRE(EnSob1_LoadNayruWalk(&owner) == nullptr && owner == nullptr);
    walk->animationData.animationHeader.staticIndexMax = 1;
    walk->type = SOH::AnimationType::Curve;
    REQUIRE(EnSob1_LoadNayruWalk(&owner) == nullptr && owner == nullptr);
    walk->type = SOH::AnimationType::Normal;
    corruptWalk = true;
    REQUIRE(EnSob1_LoadNayruWalk(&owner) == nullptr && owner == nullptr);
    corruptWalk = false;
    altAssets = false;
    REQUIRE(EnSob1_LoadNayruWalk(&owner) == nullptr && owner == nullptr);
    altAssets = true;
    auto* header = EnSob1_LoadNayruWalk(&owner);
    REQUIRE(header == &walk->animationData.animationHeader && owner != nullptr);
    std::weak_ptr<SOH::Animation> retained = walk;
    walk.reset();
    resources.erase(kWalk);
    REQUIRE(!retained.expired() && header->frameData[30] == 30);
    EnSob1_ReleaseNayruWalk(owner);
    REQUIRE(retained.expired());

    std::puts("PASS private Bomb Shop rigs, validated blink atlases, and optional walk import, bounds and lifetime");
}
