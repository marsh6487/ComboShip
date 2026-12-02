#include "2s2h/resource/importer/SkeletonFactory.h"
#include "2s2h/resource/type/Skeleton.h"
#include "soh/tests/test_require.h"
#include <fast/resource/type/DisplayList.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/utils/binarytools/BinaryWriter.h>

#include <map>

namespace {

constexpr char kStockRig[] = "objects/object_rsn/gBombShopkeeperSkel";
constexpr char kPrivateRoot[] = "alt/objects/object_rsn/NayruShopkeeper/";
const std::string kPrivateRig = std::string(kPrivateRoot) + "Skel";
constexpr uint32_t kLimbCount = 15;

std::map<std::string, std::shared_ptr<Ship::IResource>> resources;

std::string LimbPath(bool isPrivate, uint32_t index) {
    const std::string prefix = isPrivate ? std::string(kPrivateRoot) + "Rig/Limb" : "objects/object_rsn/StockLimb";
    return prefix + std::to_string(index);
}

std::string MeshPath(uint32_t index) {
    return std::string(kPrivateRoot) + "Body/Limb" + (index < 10 ? "0" : "") + std::to_string(index);
}

std::shared_ptr<SOH::SkeletonLimb> MakeLimb(const std::string& path, uint32_t index) {
    auto metadata = std::make_shared<Ship::ResourceInitData>();
    metadata->Path = path;
    auto limb = std::make_shared<SOH::SkeletonLimb>(metadata);
    limb->limbType = SOH::LimbType::Standard;
    limb->childIndex = index + 1 < kLimbCount ? index + 1 : LIMB_DONE;
    limb->siblingIndex = LIMB_DONE;
    limb->transX = 3 * index;
    limb->transY = -6 - static_cast<int16_t>(index);
    limb->transZ = 9;
    limb->dListPtr = "__OTR__" + MeshPath(index);
    limb->limbData.standardLimb = {
        { limb->transX, limb->transY, limb->transZ }, limb->childIndex, limb->siblingIndex,
        reinterpret_cast<Gfx*>(limb->dListPtr.data())
    };
    resources[path] = limb;
    return limb;
}

std::shared_ptr<SOH::Skeleton> MakeRig(bool isPrivate) {
    Ship::BinaryWriter writer;
    writer.SetEndianness(Ship::Endianness::Little);
    writer.Write(static_cast<int8_t>(SOH::SkeletonType::Flex));
    writer.Write(static_cast<int8_t>(SOH::LimbType::Standard));
    writer.Write(kLimbCount);
    writer.Write(kLimbCount);
    writer.Write(static_cast<int8_t>(SOH::LimbType::Standard));
    writer.Write(kLimbCount);
    for (uint32_t i = 0; i < kLimbCount; ++i) {
        writer.Write(LimbPath(isPrivate, i));
    }

    auto reader = std::make_shared<Ship::BinaryReader>(writer.GetStream());
    reader->SetEndianness(Ship::Endianness::Little);
    reader->Seek(0, Ship::SeekOffsetType::Start);
    auto file = std::make_shared<Ship::File>();
    file->Reader = reader;
    auto metadata = std::make_shared<Ship::ResourceInitData>();
    metadata->Path = isPrivate ? kPrivateRig : kStockRig;
    metadata->Format = RESOURCE_FORMAT_BINARY;
    SOH::ResourceFactoryBinarySkeletonV0 factory;
    auto rig = std::dynamic_pointer_cast<SOH::Skeleton>(factory.ReadResource(file, metadata));
    REQUIRE(rig && reader->GetBaseAddress() == writer.GetLength());
    resources[metadata->Path] = rig;
    return rig;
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
    return LoadResourceProcess(path, loadExact);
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

int main() {
    const auto select = [] { return EnSob1_LoadNayruSkeleton(kPrivateRig.c_str()); };
    REQUIRE(select() == nullptr);
    for (uint32_t i = 0; i < kLimbCount; ++i) {
        MakeLimb(LimbPath(false, i), i);
        MakeLimb(LimbPath(true, i), i);
        auto metadata = std::make_shared<Ship::ResourceInitData>();
        metadata->Path = MeshPath(i);
        auto mesh = std::make_shared<Fast::DisplayList>(metadata);
        mesh->Instructions.resize(1);
        gSPEndDisplayList(mesh->Instructions.data());
        resources[metadata->Path] = mesh;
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

    std::puts("PASS private Bomb Shop rig, missing or malformed resource fallback, and alternate stock limb coexistence");
}
