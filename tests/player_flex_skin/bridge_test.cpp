#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <string>
#include "global.h"
#include <fast/lus_gbi.h>
#ifdef PLAYER_SKIN_MM
#include "2s2h/resource/type/Array.h"
#include "2s2h/resource/type/Skeleton.h"
#include "mods/actors/anju_rig.h"
#else
#include "soh/resource/type/Array.h"
#include "soh/resource/type/Skeleton.h"
#endif
#include <fast/resource/type/DisplayList.h>
#include <ship/resource/type/Blob.h>

namespace Ship {
IResource::IResource(std::shared_ptr<ResourceInitData>) {}
IResource::~IResource() = default;
Blob::Blob() : Resource(nullptr) {}
void* Blob::GetPointer() { return Data.data(); }
size_t Blob::GetPointerSize() { return Data.size(); }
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
static std::shared_ptr<Ship::IResource> PlayerFlexSkin_Load(const std::string& path, bool exact = false) {
    if (!exact && alt && !path.starts_with("alt/") && resources.contains("alt/" + path)) return resources.at("alt/" + path);
    return resources.contains(path) ? resources.at(path) : nullptr;
}
#include "combo/actors/PlayerFlexSkinBridge.inc"
#include "skin_lookup.inc"
#ifdef PLAYER_SKIN_MM
#include "anju_rig.inc"
#endif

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

#ifdef PLAYER_SKIN_MM
static void CheckAnjuFrame() {
    const std::string stem = "objects/object_an1/gAnju1Skel";
    const std::string skin = "alt/" + stem + "/Skin/";
    const std::string motion = skin + "Motion/Rain/";
    const std::string posePath = motion + "Pose";
    const auto display = [] {
        auto list = std::make_shared<Fast::DisplayList>();
        list->Instructions.resize(1);
        return list;
    };
    auto half = display(), closed = display(), skirt = display(), weightedSkirt = display();
    auto dryHalfSkin = display(), rainHalfSkin = display();
    resources[skin + "Eyes/Half"] = half;
    resources[skin + "Eyes/Closed"] = closed;
    resources[skin + "Eyes/HalfSkin"] = dryHalfSkin;
    resources[skin + "Rain/Eyes/HalfSkin"] = rainHalfSkin;
    resources[motion + "Frame07"] = skirt;
    resources[motion + "WeightedFrame07"] = weightedSkirt;
    std::vector<uint16_t> poses(4 + ANJU_RIG_POSE_FRAMES * ANJU_RIG_POSE_LIMBS * 6);
    poses[0] = 0x4150;
    poses[1] = 1;
    poses[2] = ANJU_RIG_POSE_FRAMES;
    poses[3] = ANJU_RIG_POSE_LIMBS;
    const auto start = 4 + (7 * ANJU_RIG_POSE_LIMBS + 16) * 6;
    poses[start + 0] = uint16_t(-23);
    poses[start + 1] = 500;
    poses[start + 4] = uint16_t(-125);
    resources[posePath] = Palette(poses);

    SkelAnime skel{};
    skel.limbCount = ANJU_RIG_POSE_LIMBS + 1;
    skel.animLength = 44.f;
    skel.curFrame = 14.5f;
    AnjuRigDrawOptions options = { stem.c_str(), 9, 17, 3, ANJU_RIG_MOTION_RAIN, true, 0 };
    AnjuRigFrame frame;
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.head == half->GetPointer() && frame.skirt == skirt->GetPointer() &&
           frame.weightedHead == rainHalfSkin->GetPointer() && frame.weightedSkirt == weightedSkirt->GetPointer());
    assert(frame.limbs[16].position.x == -23 && frame.limbs[16].position.y == 500 &&
           frame.limbs[16].rotation.y == -125);

    skel.curFrame -= skel.animLength; // a negative cycle has the same phase
    options.eyeIndex = 6;
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.head == closed->GetPointer() && frame.weightedHead == nullptr && frame.skirt == skirt->GetPointer());

    resources.erase(motion + "WeightedFrame07");
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.skirt == skirt->GetPointer() && frame.weightedSkirt == nullptr);
    resources.erase(motion + "Frame07");
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.head == closed->GetPointer() && frame.skirt == nullptr);

    resources[motion + "Frame07"] = skirt;
    for (size_t i = 0; i < 4; ++i) {
        auto damaged = poses;
        damaged[i] ^= 0x1;
        resources[posePath] = Palette(damaged);
        AnjuRig_LoadFrame(&frame, &skel, &options);
        assert(frame.skirt == nullptr);
    }
    poses.pop_back();
    resources[posePath] = Palette(poses);
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.skirt == nullptr);

    const auto body = display();
    const auto bodyHalf = display();
    const auto bodyClosed = display();
    auto fittedPose = std::vector<uint16_t>(4 + ANJU_RIG_POSE_LIMBS * 6);
    fittedPose[0] = 0x4150;
    fittedPose[1] = fittedPose[2] = 1;
    fittedPose[3] = ANJU_RIG_POSE_LIMBS;
    fittedPose[4 + 16 * 6] = uint16_t(-796);
    fittedPose[4 + 16 * 6 + 5] = uint16_t(-1234);
    auto addFitted = [&](const std::string& prefix) {
        resources[prefix + "Pose"] = Palette(fittedPose);
        resources[prefix + "Body"] = body;
        resources[prefix + "BodyHalf"] = bodyHalf;
        resources[prefix + "BodyClosed"] = bodyClosed;
        resources[prefix + "Skirt"] = weightedSkirt;
    };
    const std::string idle = "ClockTownR8/Review/day/Idle/017/";
    const std::string cry = "ClockTownR8/Review/rain/UmbrellaCry/042/";
    const std::string stop = "ClockTownR8/Review/rain/Stop/007/";
    addFitted(idle);
    addFitted(cry);
    addFitted(stop);

    options = { stem.c_str(), 9, 17, 3, ANJU_RIG_MOTION_IDLE, false, 0 };
    skel.curFrame = 17.999f;
    skel.animLength = 1.f; // Every fitted sample follows the native frame without normalizing the clip.
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.fittedBody == bodyHalf->GetPointer() && frame.skirt == nullptr &&
           frame.weightedSkirt == weightedSkirt->GetPointer());
    assert(frame.limbs[16].position.x == -796 && frame.limbs[16].rotation.z == -1234);
    options.eyeIndex = 6;
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.fittedBody == bodyClosed->GetPointer());
    resources.erase(idle + "BodyClosed");
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.fittedBody == body->GetPointer());
    resources.erase(idle + "Skirt");
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.fittedBody == nullptr && frame.weightedSkirt == nullptr && frame.head == closed->GetPointer());
    resources[idle + "Skirt"] = weightedSkirt;
    resources.erase(idle + "Body");
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.fittedBody == nullptr && frame.weightedSkirt == nullptr);
    addFitted(idle);
    resources[idle + "Pose"] = Palette(std::vector<uint16_t>(fittedPose.size()));
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.fittedBody == nullptr && frame.weightedSkirt == nullptr);

    options.motion = ANJU_RIG_MOTION_UMBRELLA_CRY;
    options.rain = true;
    options.eyeIndex = 2;
    skel.curFrame = 99999.f;
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.fittedBody == body->GetPointer()); // The accepted Cry face is already closed.
    options.rain = false;
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.fittedBody == nullptr && frame.weightedSkirt == nullptr);

    options.motion = ANJU_RIG_MOTION_RAIN_STOP;
    options.rain = true;
    options.transitionFrame = 999;
    skel.curFrame = std::numeric_limits<float>::quiet_NaN();
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.fittedBody == bodyClosed->GetPointer() && frame.weightedSkirt == weightedSkirt->GetPointer());
    options.motion = ANJU_RIG_MOTION_UMBRELLA_CRY;
    AnjuRig_LoadFrame(&frame, &skel, &options);
    assert(frame.fittedBody == nullptr && frame.weightedSkirt == nullptr);
    std::cout << "PASS Anju frame resources: phase, signed pose data, native blink stages and variant fallbacks\n";
}
#endif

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

static void CheckNpcSprings() {
    const std::string path = "objects/shopkeeper/Nayru/Skel";
    const std::string altPath = "alt/" + path;
    void* limbs[2]{};
    void* altLimbs[2]{};
    auto rig = Rig(limbs);
    auto altRig = Rig(altLimbs);
    rig->limbType = altRig->limbType = SOH::LimbType::Standard;
    resources[path] = rig;
    resources[altPath] = altRig;

    auto words = Words();
    words[1] = 2;
    words[3] = 3;
    words.insert(words.end(), {0, 0, 0, 1, 1, 0});
    const auto hash = PlayerSpringMotion::PaletteFingerprint(words);
    std::vector<uint16_t> springs{
        0x5350, 1, 2, 2, uint16_t(hash), uint16_t(hash >> 16),
        0, 0, 0, 0, 35, 23, 45, 145,
        1, 0, 0, 0, 20, 36, 65, 45,
        1, 0, 60, 2, 1, 40,
    };
    auto mesh = std::make_shared<Fast::DisplayList>();
    mesh->Instructions.resize(1);
    const auto install = [&](const std::string& base) {
        resources[base + "/Skin/Palette"] = Palette(words);
        resources[base + "/Skin/Limbs/Limb00"] = mesh;
        resources[base + "/Skin/Springs"] = Palette(springs);
    };
    install(path);
    const auto plan = NpcFlexSkin_GetPlan(limbs, 2, ("__OTR__" + path).c_str());
    assert(plan && PlayerFlexSkin_MatrixCount(plan) == 3);
    assert(!NpcFlexSkin_GetPlan(limbs, 1, path.c_str()));
    assert(!NpcFlexSkin_GetPlan(limbs, 2, altPath.c_str()));
    assert(!NpcFlexSkin_GetPlan(altLimbs, 2, path.c_str()));
    alt = true;
    assert(NpcFlexSkin_GetPlan(limbs, 2, path.c_str()) == plan);
    assert(!NpcFlexSkin_GetPlan(altLimbs, 2, path.c_str())); // Alt rig does not borrow the base palette.
    install(altPath);
    const auto altPlan = NpcFlexSkin_GetPlan(altLimbs, 2, path.c_str());
    assert(altPlan && altPlan != plan);
    alt = false;
    assert(NpcFlexSkin_GetPlan(altLimbs, 2, altPath.c_str()) == altPlan); // Caller pinned the alternate rig.

    PlayState play{};
    Actor first{}, second{};
    gPlayState = &play;
    MtxF native[2]{};
    for (auto& matrix : native)
        matrix.xx = matrix.yy = matrix.zz = matrix.ww = 1.f;
    Vec3f offsets[PLAYER_SKIN_MAX_SPRINGS]{};
    jiggleEnabled = true;
    assert(NpcFlexSkin_PrepareSprings(plan, &play, &first, native, offsets));
    assert(offsets[0].x == 0.f && offsets[1].y == 0.f);
    ++play.gameplayFrames;
    native[0].xw = 5.f;
    native[1].yw = 3.f;
    assert(NpcFlexSkin_PrepareSprings(plan, &play, &first, native, offsets));
    const float hair = offsets[0].x;
    const float chest = offsets[1].y;
    assert(hair < 0.f && hair >= -1.45f && chest < 0.f && chest >= -.45f);
    assert(offsets[0].y == 0.f && offsets[1].x == 0.f);
    MtxF skin{};
    PlayerFlexSkin_BlendMatrix(plan, 1, native, &skin, offsets);
    assert(std::abs(skin.xw - (native[0].xw + .6f * hair)) < 1e-6f && skin.yw == 0.f);
    PlayerFlexSkin_BlendMatrix(plan, 2, native, &skin, offsets);
    assert(std::abs(skin.yw - (native[1].yw + .4f * chest)) < 1e-6f && skin.xw == 0.f);
    assert(NpcFlexSkin_PrepareSprings(plan, &play, &second, native, offsets) && offsets[0].x == 0.f);
    assert(NpcFlexSkin_PrepareSprings(plan, &play, &first, native, offsets) && offsets[0].x == hair);
    jiggleEnabled = false;
    assert(!NpcFlexSkin_PrepareSprings(plan, &play, &first, native, offsets));
    PlayerFlexSkin_BlendMatrix(plan, 1, native, &skin, nullptr);
    assert(skin.xw == native[0].xw); // The live setting keeps the fitted rest mesh.
    jiggleEnabled = true;
    assert(NpcFlexSkin_PrepareSprings(plan, &play, &first, native, offsets) && offsets[0].x == 0.f);

    PlayerFlexSkin_ClearCache();
    springs[4] ^= 1;
    resources[path + "/Skin/Springs"] = Palette(springs);
    const auto noSprings = NpcFlexSkin_GetPlan(limbs, 2, path.c_str());
    assert(noSprings && !NpcFlexSkin_PrepareSprings(noSprings, &play, &first, native, offsets));
    gPlayState = nullptr;
    jiggleEnabled = false;
    PlayerFlexSkin_ClearCache();
    std::cout << "PASS NPC springs: exact active and alternate rigs, independent hair and chest, actor histories and live toggle\n";
}

static void CheckVolume(const std::string& base, void** skeleton) {
    const auto fingerprint = PlayerSpringMotion::PaletteFingerprint(Words());
    const std::vector<uint16_t> words{ 0x5650, 1, uint16_t(fingerprint), uint16_t(fingerprint >> 16), 1, 0, 100 };
    MtxF native[2]{};
    for (auto& matrix : native)
        matrix.xx = matrix.yy = matrix.zz = matrix.ww = 1.f;
    // A 120-degree joint rotation about the child pivot, x=1.
    native[1].xx = native[1].yy = -.5f;
    native[1].yx = std::sqrt(3.f) / 2.f;
    native[1].xy = -native[1].yx;
    native[1].xw = 1.f;
    const auto sample = [&](const std::vector<uint16_t>& resource) {
        PlayerFlexSkin_ClearCache();
        resources[base + "Volume"] = Palette(resource);
        auto plan = PlayerFlexSkin_GetPlan(skeleton, 2);
        MtxF result{};
        assert(plan && PlayerFlexSkin_MatrixCount(plan) == 1);
        PlayerFlexSkin_BlendMatrix(plan, 0, native, &result, nullptr);
        return result;
    };
    const auto fixed = sample(words);
    assert(std::abs(std::hypot(fixed.xx, fixed.yx) - 1.f) < .002f);
    assert(std::abs(fixed.xx + fixed.xw - 1.f) < 1e-6f);
    assert(std::abs(fixed.yx + fixed.yw) < 1e-6f);
    assert(fixed.zz == 1.f);
    for (int index : { 0, 1, 2, 3, 4, 5, 6 }) {
        auto invalid = words;
        invalid[index] = 0xffff;
        const auto ordinary = sample(invalid);
        assert(std::abs(std::hypot(ordinary.xx, ordinary.yx) - .5f) < 1e-6f);
    }
    native[1].zz = 2.f;
    const auto uneven = sample(words);
    assert(std::abs(std::hypot(uneven.xx, uneven.yx) - .5f) < 1e-6f);
    resources.erase(base + "Volume");
    PlayerFlexSkin_ClearCache();
    std::cout << "PASS optional skin volume preserves the joint pivot and keeps malformed or nonuniform rows linear\n";
}


class SourceTestVertices final : public Ship::Resource<Vtx>, public Fast::IVertexSource {
  public:
    SourceTestVertices() : Resource(nullptr) {}
    Vtx* GetPointer() override { return vertices.data(); }
    size_t GetPointerSize() override { return vertices.size() * sizeof(Vtx); }
    uint32_t GetVertexRecordSize() const override { return 16; }
    std::vector<Vtx> vertices;
};

static void CheckSourceSkin() {
    const std::string objectRoot = "objects/player_fixture/";
    const std::string path = objectRoot + "FittedPlayerRig";
    const auto base = path + "/Skin/";
    const auto source = base + "Source/";
    const auto geometry = source + "Meshes/Skin/Limb01/Mat0";
    const auto seam = source + "Meshes/Cosmetics/Skin/Limb01/0_accent";
    const auto materialPath = objectRoot + "Cosmetics/Materials/accent";
    const auto vertexPath = geometry + "/Vertices";
    const auto seamPath = seam + "/Vertices";
    void* limbs[2]{};
    auto rig = Rig(limbs);
    rig->skeletonData.flexSkeletonHeader.dListCount = 18;
    resources[path] = rig;
    std::vector<uint16_t> palette{ 0x4e53, 2, 18, 1 };
    for (int bone = 0; bone < 18; ++bone) {
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 4; ++col) {
                auto bits = std::bit_cast<uint32_t>(row == col ? 1.f : 0.f);
                palette.push_back(bits);
                palette.push_back(bits >> 16);
            }
    }
    palette.insert(palette.end(), {0, 1, 8});
    resources[base + "Palette"] = Palette(palette);
    auto legacy = std::make_shared<Fast::DisplayList>();
    legacy->Instructions.resize(1);
    resources[base + "Limbs/Limb01"] = legacy;

    auto weights = std::make_shared<Ship::Blob>();
    auto& data = weights->Data;
    data = {'R','I','G','V','1',0,0,0};
    const auto word = [&](uint32_t value) {
        for (int i = 0; i < 4; ++i)
            data.push_back(value >> (i*8));
    };
    const auto fp = [&](float value) { word(std::bit_cast<uint32_t>(value)); };
    word(1); word(18); word(2); // source vertices, carriers, Vtx streams
    for (int bone = 0; bone < 18; ++bone)
        for (int col = 0; col < 4; ++col)
            for (int row = 0; row < 4; ++row)
                fp(col == row ? 1.f : 0.f);
    fp(0.f); fp(0.f); fp(0.f);
    fp(.25f); fp(.25f); fp(.5f);
    for (int bone = 3; bone < 18; ++bone)
        fp(0.f);
    for (const auto& [path, count] : { std::pair{ vertexPath, 2u }, std::pair{ seamPath, 1u } }) {
        const auto tagged = "__OTR__" + path;
        word(tagged.size()); word(count);
        data.insert(data.end(), tagged.begin(), tagged.end());
    }
    data.resize(data.size()+16); // production BlobFactory padding
    resources[source+"Weights"] = weights;

    auto bind = std::make_shared<SourceTestVertices>();
    bind->vertices.resize(2);
    bind->vertices[0].n.n[0] = 127;
    bind->vertices[1].n.n[1] = 127;
    resources[vertexPath] = bind;
    auto seamBind = std::make_shared<SourceTestVertices>();
    seamBind->vertices.push_back(bind->vertices[0]);
    seamBind->vertices[0].n.tc[0] = 640;
    seamBind->vertices[0].n.a = 96;
    resources[seamPath] = seamBind;
    const auto makeList = [](std::initializer_list<std::pair<uintptr_t, uint64_t>> commands) {
        auto list = std::make_shared<Fast::DisplayList>();
        list->UCode = ucode_f3dex2;
        for (auto [opcode, hash] : commands) {
            Gfx command{}, reference{};
            command.words.w0 = opcode;
            reference.words.w0 = hash >> 32;
            reference.words.w1 = uint32_t(hash);
            list->Instructions.push_back(command);
            list->Instructions.push_back(reference);
        }
        Gfx end{};
        end.words.w0 = 0xdf000000;
        list->Instructions.push_back(end);
        return list;
    };
    resources[geometry] = makeList({ { 0x32002004, CRC64(vertexPath.c_str()) } });
    auto material = std::make_shared<Fast::DisplayList>();
    material->Instructions.resize(2);
    material->Instructions[0].words.w0 = 0xFA000000;
    material->Instructions[1].words.w0 = 0xDF000000;
    resources[materialPath] = material;
    resources[seam] = makeList({ { 0x31000000, CRC64(materialPath.c_str()) }, { 0x32001002, CRC64(seamPath.c_str()) } });
    const auto wrapper = source + "Limbs/Limb01";
    const auto wrapperList = makeList({ { 0x31000000, CRC64(geometry.c_str()) }, { 0x31000000, CRC64(seam.c_str()) } });
    resources[wrapper] = wrapperList;
    privatePath = path.c_str();
    privateSkeleton = limbs;

    PlayState play{};
    Player player{};
    GraphicsContext graphics{};
    Vec3s joints[19]{};
    play.state.gfxCtx = &graphics;
    gPlayState = &play;
#ifdef PLAYER_SKIN_MM
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
#else
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head = &player.actor;
#endif
    player.skelAnime.jointTable = joints;
    MtxF native[18]{};
    for (auto& matrix : native)
        matrix.xx = matrix.yy = matrix.zz = matrix.ww = 1;
    native[1].xw = 8.f;
    native[2].xw = 10.f;
    assert(PlayerFlexSkin_SourceSkinVersion() == 1);
    auto plan = PlayerFlexSkin_GetPlan(limbs, 18);
    assert(plan && !PlayerFlexSkin_PrepareSource(plan, &play, &player, joints+1, native, nullptr));
    const auto drawPose = [&]() {
        auto* prepared = static_cast<PlayerSkinSourceFrame*>(
            PlayerFlexSkin_PrepareSource(plan, &play, &player, joints, native, nullptr));
        assert(prepared);
        const auto root = PlayerFlexSkin_SourceLimb(plan, prepared, legacy->GetPointer());
        assert(root && root[0].words.w0 == 0xDE000000 && root[1].words.w0 == 0xDE000000);
        const auto mesh = reinterpret_cast<const Gfx*>(root[0].words.w1);
        assert(mesh[0].words.w0 == 0x48002004 &&
               mesh[0].words.w1 == reinterpret_cast<uintptr_t>(prepared->vertices[0].data()));
        return prepared;
    };
    const auto* firstDraw = drawPose();
    const auto* first = firstDraw->vertices[0].data();
    const auto& firstSeam = firstDraw->vertices[1][0];
    assert(firstDraw->pose.size() == 2 && firstSeam.n.ob[0] == 7);
    assert(firstSeam.n.n[0] == 127 && first[1].n.n[1] == 127 && first[1].n.n[0] == 0);
    assert(firstSeam.n.tc[0] == 640 && firstSeam.n.a == 96 && first[0].n.tc[0] == 0);
    assert(first->n.ob[0] == 7 && bind->vertices[0].n.ob[0] == 0);
    native[2].xw = 14;
    const auto second = drawPose()->vertices[0].data();
    assert(second!=first && second->n.ob[0] == 9 && first->n.ob[0] == 7);
    ++graphics.gfxPoolIdx;
    auto& interpolation = Combo::GetPlayerSkinFrameInterpolation<Vtx>();
    interpolation.StartFrame(true);
    const auto* previousDraw = drawPose();
    const auto next = previousDraw->vertices[0].data();
    assert(next!=first && next!=second && next->n.ob[0] == 9 && first->n.ob[0] == 7);
    assert(bind->vertices[0].n.ob[0] == 0);

    ++graphics.gfxPoolIdx;
    ++play.gameplayFrames;
    interpolation.StartFrame(true);
    native[2].xw = 18;
    native[0].xx = native[0].yy = 0.f;
    native[0].yx = 1.f;
    native[0].xy = -1.f;
    const auto* currentDraw = drawPose();
    std::vector<Fast::VertexInterpolationRange> ranges;
    for (const float step : { 1.f / 3, 2.f / 3 }) {
        ranges.clear();
        interpolation.AppendRanges(step, ranges);
        assert(ranges.size() == currentDraw->vertices.size());
        for (size_t mesh = 0; mesh < currentDraw->vertices.size(); ++mesh) {
            const auto& vertices = currentDraw->vertices[mesh];
            for (size_t vertex = 0; vertex < vertices.size(); ++vertex) {
                Vtx expected = vertices[vertex];
                Combo::BlendRenderVertex(previousDraw->vertices[mesh][vertex], expected, step, true);
                const auto* actual = Fast::ResolveInterpolatedVertices(&vertices[vertex], ranges);
                assert(actual != &vertices[vertex] && std::memcmp(&expected, actual, sizeof(Vtx)) == 0);
            }
        }
    }
    ++graphics.gfxPoolIdx;
    ++play.gameplayFrames;
    ++play.roomCtx.curRoom.num;
    interpolation.StartFrame(true);
    drawPose();
    ranges.clear();
    interpolation.AppendRanges(.5f, ranges);
    assert(ranges.empty());
    interpolation.StartFrame(false);

    // Keep the legacy resolver functional when a Source child DL points outside
    // its inventory or a Source mesh points at an undeclared vertex resource.
    for (int failure = 0; failure < 2; ++failure) {
        PlayerFlexSkin_ClearCache();
        const auto invalid = CRC64("objects/undeclared");
        if (failure==0)
            resources[wrapper] = makeList({ { 0x31000000, invalid } });
        else {
            resources[wrapper] = wrapperList;
            resources[geometry] = makeList({ { 0x32002004, invalid } });
        }
        plan = PlayerFlexSkin_GetPlan(limbs, 18);
        assert(plan && !PlayerFlexSkin_PrepareSource(plan, &play, &player, joints, native, nullptr));
        Gfx original{};
        assert(PlayerFlexSkin_SelectLimb(plan, 2, &original, &original)==legacy->GetPointer());
    }
    gPlayState = nullptr;
    privatePath = nullptr;
    privateSkeleton = nullptr;
    PlayerFlexSkin_ClearCache();
    std::cout << "PASS Blender source weights: shared poses, distinct normals and UVs, interpolation, isolated draw buffers, and fallback\n";
}

int main() {
    CheckNpcSprings();
#ifdef PLAYER_SKIN_MM
    CheckAnjuFrame();
#endif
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
    CheckVolume(base, limbs);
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
    CheckSourceSkin();
    std::cout << "PASS production player palette resolver/blend: bind/rest/bend, missing/invalid, Alt, private o2r, rigid/equipment/hidden fallbacks\n";
}
