#include "soh/soh/resource/type/Skeleton.h"
#include "soh/tests/test_require.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace {
constexpr char kPath[] = "objects/object_bg/gTreasureChestShopGalSkel";
constexpr char kPalette[] = "objects/object_bg/gTreasureChestShopGalSkel/Skin/Palette";
constexpr int kLimbs = 23;
constexpr int kMatrices = 16;
bool altEnabled = false;
bool basePalette = false;
bool altPalette = false;
bool validPlan = false;
unsigned planQueries = 0;
void** planSegment = nullptr;
}

// Use the host rig and limb types with controlled resource and plan lookups.
namespace Ship {
struct ResourceManager {
    std::shared_ptr<IResource> base;
    std::shared_ptr<IResource> alt;
    unsigned loads = 0;

    std::shared_ptr<IResource> LoadResource(const std::string& path) {
        REQUIRE(path == kPath);
        ++loads;
        return altEnabled && alt ? alt : base;
    }
};

struct Context {
    static Context* GetRawInstance() {
        static Context context;
        return &context;
    }

    ResourceManager* GetResourceManager() { return &manager; }
    ResourceManager manager;
};
}

static bool ResourceMgr_FileExists(std::string_view path) {
    REQUIRE(path == kPalette);
    return basePalette;
}

static bool ResourceMgr_FileAltExists(std::string_view path) {
    REQUIRE(path == kPalette);
    return altPalette;
}

static bool ResourceMgr_IsAltAssetsEnabled() { return altEnabled; }

extern "C" const void* NpcFlexSkin_GetPlan(void** skeleton, s32 count, const char* path) {
    REQUIRE(count == kMatrices && std::string_view(path) == kPath);
    ++planQueries;
    return validPlan && skeleton == planSegment ? skeleton : nullptr;
}

#include "gal_skin_rig.inc"

static std::shared_ptr<SOH::Skeleton> MakeRig(const std::array<StandardLimb, kLimbs>& nativeLimbs) {
    auto rig = std::make_shared<SOH::Skeleton>(std::make_shared<Ship::ResourceInitData>());
    rig->type = SOH::SkeletonType::Flex;
    rig->limbType = SOH::LimbType::Standard;
    rig->limbCount = kLimbs;
    rig->dListCount = kMatrices;
    for (const auto& nativeLimb : nativeLimbs) {
        auto limb = std::make_shared<SOH::SkeletonLimb>(std::make_shared<Ship::ResourceInitData>());
        limb->limbType = SOH::LimbType::Standard;
        limb->limbData.standardLimb = { { 3, 8, 13 }, nativeLimb.child, nativeLimb.sibling, nativeLimb.dList };
        rig->skeletonHeaderSegments.push_back(limb->GetRawPointer());
        rig->limbResources.push_back(limb);
    }
    rig->skeletonData.flexSkeletonHeader = {
        { rig->skeletonHeaderSegments.data(), kLimbs, SKELANIME_TYPE_FLEX }, kMatrices
    };
    return rig;
}

int main() {
    Gfx list{};
    std::array<StandardLimb, kLimbs> nativeLimbs{};
    std::array<void*, kLimbs> nativeSegments{};
    for (int i = 0; i < kLimbs; ++i) {
        nativeLimbs[i].child = i + 1 == kLimbs ? LIMB_DONE : i + 1;
        nativeLimbs[i].sibling = LIMB_DONE;
        nativeLimbs[i].dList = i < kMatrices ? &list : nullptr;
        nativeSegments[i] = &nativeLimbs[i];
    }
    FlexSkeletonHeader native = { { nativeSegments.data(), kLimbs, SKELANIME_TYPE_FLEX }, kMatrices };
    auto& manager = Ship::Context::GetRawInstance()->manager;
    auto rig = MakeRig(nativeLimbs);
    auto altRig = MakeRig(nativeLimbs);
    manager.base = rig;
    manager.alt = altRig;
    const auto pick = [&] {
        return MmAssets_GetTreasureChestShopGalSkinRig("__OTR__objects/object_bg/gTreasureChestShopGalSkel", &native);
    };

    altPalette = true;
    REQUIRE(!pick() && manager.loads == 0 && planQueries == 0);
    altEnabled = true;
    planSegment = altRig->skeletonHeaderSegments.data();
    REQUIRE(!pick() && manager.loads == 1 && planQueries == 1);
    validPlan = true;
    REQUIRE(pick() == altRig->GetRawPointer());
    planSegment = nativeSegments.data();
    REQUIRE(!pick());
    altEnabled = false;
    REQUIRE(!pick());

    basePalette = true;
    planSegment = rig->skeletonHeaderSegments.data();
    REQUIRE(pick() == rig->GetRawPointer());
    REQUIRE(native.sh.segment == nativeSegments.data() && native.dListCount == kMatrices);

    const auto rejectBeforePlan = [&] {
        const unsigned queries = planQueries;
        REQUIRE(!pick() && planQueries == queries);
    };
    rig->limbCount--;
    rejectBeforePlan();
    rig->limbCount++;
    rig->dListCount--;
    rejectBeforePlan();
    rig->dListCount++;
    auto& limb = static_cast<SOH::SkeletonLimb&>(*rig->limbResources[4]);
    limb.limbType = SOH::LimbType::LOD;
    rejectBeforePlan();
    limb.limbType = SOH::LimbType::Standard;
    limb.limbData.standardLimb.child = LIMB_DONE;
    rejectBeforePlan();
    limb.limbData.standardLimb.child = nativeLimbs[4].child;
    limb.limbData.standardLimb.dList = nullptr;
    rejectBeforePlan();
    limb.limbData.standardLimb.dList = &list;
    rig->skeletonHeaderSegments[4] = &nativeLimbs[4];
    rejectBeforePlan();
    rig->skeletonHeaderSegments[4] = limb.GetRawPointer();
    REQUIRE(pick() == rig->GetRawPointer());
    std::puts("PASS OoT static Gal rig placement: matching pose slots, active sidecar, and stock fallback guards");
}
