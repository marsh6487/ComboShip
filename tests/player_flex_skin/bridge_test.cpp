#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include "global.h"
#include <fast/lus_gbi.h>
#ifdef PLAYER_SKIN_MM
#include "2s2h/resource/type/Array.h"
#include "2s2h/resource/type/Skeleton.h"
#else
#include "soh/resource/type/Array.h"
#include "soh/resource/type/Skeleton.h"
#endif
#include <fast/resource/type/DisplayList.h>

namespace Ship {
IResource::IResource(std::shared_ptr<ResourceInitData>) {}
IResource::~IResource() = default;
}
namespace SOH {
Array::Array() : Resource(nullptr) {}
void* Array::GetPointer() { return nullptr; }
size_t Array::GetPointerSize() { return 0; }
SkeletonData* Skeleton::GetPointer() { return &skeletonData; }
size_t Skeleton::GetPointerSize() { return sizeof(skeletonData); }
std::vector<SkeletonPatchInfo> SkeletonPatcher::skeletons;
}
namespace Fast {
DisplayList::DisplayList() : Resource(nullptr) {}
DisplayList::~DisplayList() = default;
Gfx* DisplayList::GetPointer() { return Instructions.data(); }
size_t DisplayList::GetPointerSize() { return Instructions.size() * sizeof(Gfx); }
}
static bool alt;
static bool jiggleEnabled, springHostEligible = true;
PlayState* gPlayState;
extern "C" int32_t CVarGetInteger(const char* name, int32_t fallback) {
    assert(std::string_view(name) == "gEnhancements.PlayerJigglePhysics" && fallback == 0);
    return jiggleEnabled;
}
static bool PlayerFlexSkin_SpringHostEligible(const Player&) { return springHostEligible; }
static s16& PlayerFlexSkin_SpringScene(PlayState& play) {
#ifdef PLAYER_SKIN_MM
    return play.sceneId;
#else
    return play.sceneNum;
#endif
}
static std::map<std::string, std::shared_ptr<Ship::IResource>> resources;
static const char* privatePath;
static void** privateSkeleton;
extern "C" bool ResourceMgr_IsAltAssetsEnabled() { return alt; }
extern "C" const char* PakLoader_GetSkinSkeletonPath(void** skeleton) {
    return skeleton == privateSkeleton ? privatePath : nullptr;
}
static std::shared_ptr<Ship::IResource> PlayerFlexSkin_Load(const std::string& path) {
    if (alt && !path.starts_with("alt/") && resources.contains("alt/" + path)) return resources.at("alt/" + path);
    return resources.contains(path) ? resources.at(path) : nullptr;
}
#include "combo/actors/PlayerFlexSkinBridge.inc"
#include "skin_lookup.inc"

static std::vector<uint16_t> Words() {
    std::vector<uint16_t> words{0x4e53, 1, 2, 1};
    for (int bone = 0; bone < 2; ++bone)
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 4; ++col) {
                float value = row == col ? 1.f : (bone == 1 && row == 0 && col == 3 ? -1.f : 0.f);
                uint32_t bits; std::memcpy(&bits, &value, sizeof(bits));
                words.push_back(bits); words.push_back(bits >> 16);
            }
    words.insert(words.end(), {0, 1, 8});
    return words;
}
static std::shared_ptr<SOH::Array> Palette(std::vector<uint16_t> words) {
    auto array = std::make_shared<SOH::Array>();
    array->ArrayType = SOH::ArrayResourceType::Scalar;
    array->ArrayScalarType = SOH::ScalarType::ZSCALAR_U16;
    array->ArrayCount = words.size();
    for (auto word : words) { SOH::ScalarData scalar{}; scalar.u16 = word; array->Scalars.push_back(scalar); }
    return array;
}
static std::shared_ptr<SOH::Skeleton> Rig(void** limbs) {
    auto rig = std::make_shared<SOH::Skeleton>();
    rig->type = SOH::SkeletonType::Flex;
    rig->limbType = SOH::LimbType::LOD;
    rig->limbCount = 2;
    rig->skeletonData.flexSkeletonHeader.sh.segment = limbs;
    rig->skeletonData.flexSkeletonHeader.dListCount = 2;
    return rig;
}
static void CheckSprings(const std::string& base, void** skeleton, const void* ordinaryPlan) {
    PlayState play{};
    Player player{};
    Vec3s joints[3]{};
    gPlayState = &play;
#ifdef PLAYER_SKIN_MM
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
#else
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head = &player.actor;
#endif
    player.skelAnime.jointTable = joints;
    MtxF native[2]{};
    for (auto& matrix : native)
        matrix.xx = matrix.yy = matrix.zz = matrix.ww = 1;
    Vec3f offsets[PLAYER_SKIN_MAX_SPRINGS]{};
    const auto fingerprint = PlayerSpringMotion::PaletteFingerprint(Words());
    std::vector<uint16_t> words{
        0x5350, 1, 1, 1, uint16_t(fingerprint), uint16_t(fingerprint >> 16),
        1, 0, 10, 0, 45, 25, 45, 200, // anchor at slot 1 + a local Y offset
        0, 0, 50,
    };
    const auto prepare = [&](const void* plan) {
        return PlayerFlexSkin_PrepareSprings(plan, &play, &player, joints, native, offsets);
    };
    jiggleEnabled = true;
    assert(!prepare(ordinaryPlan));
    for (auto badField : {0, 1, 2, 3, 4, 6, 10, 11, 12, 13, 14, 15, 16}) {
        auto malformed = words;
        malformed[badField] = 0xffff;
        PlayerFlexSkin_ClearCache();
        resources[base + "Springs"] = Palette(malformed);
        const auto plan = PlayerFlexSkin_GetPlan(skeleton, 2);
        assert(plan && !prepare(plan));
    }
    PlayerFlexSkin_ClearCache();
    resources[base + "Springs"] = Palette(words);
    const auto plan = PlayerFlexSkin_GetPlan(skeleton, 2);
    jiggleEnabled = false;
    assert(plan && !prepare(plan));
    jiggleEnabled = true;
    assert(!PlayerFlexSkin_PrepareSprings(plan, &play, &player, joints + 1, native, offsets));
    assert(!PlayerFlexSkin_PrepareSprings(plan, &play, &play, joints, native, offsets));
    assert(prepare(plan) && offsets[0].x == 0.f);
    ++play.gameplayFrames;
    // The anchor rotates while the actor remains in place. Its local tip drives the spring.
    native[1].xy = -1.f;
    assert(prepare(plan) && offsets[0].x > 0.5f && offsets[0].x <= 2.f);
    const float offset = offsets[0].x;
    assert(prepare(plan) && offsets[0].x == offset); // repeat draw in the same update
    MtxF ordinary{}, animated{};
    PlayerFlexSkin_BlendMatrix(plan, 0, native, &ordinary, nullptr);
    PlayerFlexSkin_BlendMatrix(plan, 0, native, &animated, offsets);
    assert(std::abs(animated.xw - ordinary.xw - offset / 2.f) < 1e-6 && animated.xx == ordinary.xx);
    bool overshot = false;
    for (int i = 0; i < 80; ++i) {
        ++play.gameplayFrames;
        assert(prepare(plan) && std::abs(offsets[0].x) <= 2.f);
        overshot |= offsets[0].x < -0.01f;
    }
    assert(overshot && std::abs(offsets[0].x) < 0.001f);
    const auto translate = [&](float x) {
        ++play.gameplayFrames;
        native[1].xw += x;
        assert(prepare(plan));
    };
    translate(6.f);
    assert(offsets[0].x < 0.f);
    for (int i = 0; i < 80; ++i)
        translate(1.f);
    assert(std::abs(offsets[0].x) < 0.001f);
    jiggleEnabled = false;
    assert(!prepare(plan));
    jiggleEnabled = true;
    assert(prepare(plan) && offsets[0].x == 0.f);
    translate(6.f);
    springHostEligible = false;
    assert(!prepare(plan));
    springHostEligible = true;
    assert(prepare(plan) && offsets[0].x == 0.f);
    translate(100.f);
    assert(offsets[0].x == 0.f); // teleport
    translate(6.f);
    ++PlayerFlexSkin_SpringScene(play);
    assert(prepare(plan) && offsets[0].x == 0.f);
    translate(6.f);
    play.gameplayFrames += 8;
    assert(prepare(plan) && offsets[0].x == 0.f);
    translate(6.f);
    assert(!prepare(nullptr));
    assert(prepare(plan) && offsets[0].x == 0.f);
    gPlayState = nullptr;
    PlayerFlexSkin_ClearCache();
    std::cout << "PASS model springs: opt-in, profile validation, animation drive, bounds, settling and live resets\n";
}
int main() {
    const std::string path = "objects/object_link_boy/gLinkAdultSkel";
    const std::string base = path + "/Skin/";
    void* limbs[2]{}; void* other[2]{};
    SkelAnime skel{}; skel.skeleton = limbs;
    SOH::SkeletonPatcher::skeletons.push_back({&skel, path});
    auto rig = Rig(limbs); resources[path] = rig;
    Gfx rigid[1]{}, equipment[1]{};
    auto mesh = std::make_shared<Fast::DisplayList>(); mesh->Instructions.resize(1);
    assert(!PlayerFlexSkin_GetPlan(limbs, 2));
    resources[base + "Palette"] = Palette(Words());
    assert(!PlayerFlexSkin_GetPlan(limbs, 2)); // no weighted companion
    resources[base + "Limbs/Limb00"] = mesh;
    auto plan = PlayerFlexSkin_GetPlan(limbs, 2);
    assert(plan && PlayerFlexSkin_MatrixCount(plan) == 1);
    assert(PlayerFlexSkin_SelectLimb(plan, 1, rigid, rigid) == mesh->GetPointer());
    assert(PlayerFlexSkin_SelectLimb(plan, 2, rigid, rigid) == rigid); // partial body opt-in
    assert(PlayerFlexSkin_SelectLimb(plan, 1, equipment, rigid) == equipment);
    assert(!PlayerFlexSkin_SelectLimb(plan, 1, nullptr, rigid));
    assert(PlayerFlexSkin_SelectLimb(nullptr, 1, rigid, rigid) == rigid);
    MtxF native[2]{}; for (auto& matrix : native) matrix.xx = matrix.yy = matrix.zz = matrix.ww = 1;
    native[1].xw = 1;
    MtxF result{};
    PlayerFlexSkin_BlendMatrix(plan, 0, native, &result, nullptr);
    assert(result.xx == 1 && result.yy == 1 && result.zz == 1 && result.xw == 0);
    native[1].xx = native[1].yy = 0; native[1].yx = 1; native[1].xy = -1;
    PlayerFlexSkin_BlendMatrix(plan, 0, native, &result, nullptr);
    assert(std::abs(result.xx * 1.f + result.xy * .2f + result.xw - .9f) < 1e-6);
    assert(std::abs(result.yx * 1.f + result.yy * .2f + result.yw - .1f) < 1e-6);
    assert(!PlayerFlexSkin_GetPlan(limbs, 3));
    assert(!PlayerFlexSkin_GetPlan(other, 2));
    CheckSprings(base, limbs, plan);
    // Limb-local vertices in NS/v2 retain the exact native matrix, including translation.
    auto nativeCopy = Words();
    nativeCopy[nativeCopy.size() - 3] = 1;
    nativeCopy.back() = 0;
    assert(!PlayerFlexSkin::Decode(nativeCopy, 2)); // NS/v1 still rejects a native copy.
    nativeCopy[1] = 2;
    const auto copyPlan = PlayerFlexSkin::Decode(nativeCopy, 2);
    assert(copyPlan);
    PlayerFlexSkin::Matrix inputs[2];
    for (int i = 0; i < 2; ++i)
        std::memcpy(inputs[i].data(), &native[i], sizeof(MtxF));
    assert(PlayerFlexSkin::Blend(*copyPlan, 0, inputs) == inputs[1]);
    // Invalid sidecars never activate weighted companions.
    auto good = Words();
    for (int type = 0; type < 10; ++type) {
        auto words = good;
        if (type == 0) words[0] = 0;
        if (type == 1) words[2] = 3;
        if (type == 2) words[3] = 255;
        if (type == 3) words.back() = 16;
        if (type == 4) words[words.size() - 2] = 2;
        if (type == 5) words.pop_back();
        if (type == 6) { words[4] = 0; words[5] = 0x7fc0; } // NaN, even with fast-math
        if (type == 7) { words[4] = 0; words[5] = 0; } // singular inverse
        if (type == 8) { words[4] = 0; words[5] = 0x7f80; } // infinity
        if (type == 9) { words[4] = 0xffff; words[5] = 0x7f7f; } // oversized finite
        resources[base + "Palette"] = Palette(words);
        assert(!PlayerFlexSkin_GetPlan(limbs, 2));
    }
    resources[base + "Palette"] = Palette(good);
    // Alt lookup must agree with the actual skeleton pointer, not only its alias.
    auto altRig = Rig(other);
    resources["alt/" + path] = altRig;
    resources["alt/" + base + "Palette"] = Palette(good);
    auto altMesh = std::make_shared<Fast::DisplayList>(); altMesh->Instructions.resize(1);
    resources["alt/" + base + "Limbs/Limb00"] = altMesh;
    alt = true;
    assert(!PlayerFlexSkin_GetPlan(limbs, 2));
    skel.skeleton = other;
    auto alternate = PlayerFlexSkin_GetPlan(other, 2);
    assert(alternate && PlayerFlexSkin_SelectLimb(alternate, 1, rigid, rigid) == altMesh->GetPointer());
    alt = false;
    assert(!PlayerFlexSkin_GetPlan(other, 2));
    skel.skeleton = limbs;
    assert(PlayerFlexSkin_GetPlan(limbs, 2));
    // A private o2r body resolves its own palette; raw PAKs have no such API path.
    privatePath = "__OTR__objects/din/winter/Skel"; privateSkeleton = other;
    resources["objects/din/winter/Skel"] = altRig;
    resources["objects/din/winter/Skel/Skin/Palette"] = Palette(good);
    resources["objects/din/winter/Skel/Skin/Limbs/Limb00"] = mesh;
    assert(PlayerFlexSkin_GetPlan(other, 2));
    privatePath = nullptr;
    assert(!PlayerFlexSkin_GetPlan(other, 2));
#ifdef PLAYER_SKIN_MM
    SOH::SkeletonPatcher::skeletons.clear();
    alt = true;
    assert(!PlayerFlexSkin_GetPlan(limbs, 2));
    assert(!PlayerFlexSkin_GetPlan(other, 3));
    const auto directAdultPlan = PlayerFlexSkin_GetPlan(other, 2);
    assert(directAdultPlan && PlayerFlexSkin_MatrixCount(directAdultPlan) == 1);
    assert(PlayerFlexSkin_SelectLimb(directAdultPlan, 1, rigid, rigid) == altMesh->GetPointer());
    assert(PlayerFlexSkin_SelectLimb(directAdultPlan, 1, equipment, rigid) == equipment);
    resources.erase("alt/" + base + "Palette");
    assert(!PlayerFlexSkin_GetPlan(other, 2)); // no borrowing a base palette
    alt = false;
    assert(!PlayerFlexSkin_GetPlan(other, 2));
    std::cout << "PASS 2Ship direct Adult Link skinning, without a registered skeleton or Pak Loader\n";
#endif
    std::cout << "PASS production player palette resolver/blend: bind/rest/bend, missing/invalid, Alt, private o2r, rigid/equipment/hidden fallbacks\n";
}
