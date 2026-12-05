#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <vector>
#include "global.h"
#include "combo/actors/PlayerFlexSkin.h"
#include "combo/actors/SeasonalIdle.h"
#include "combo/actors/PlayerFlexSkinPolicy.h"
static MtxF current;
static std::vector<MtxF> stack;
static std::map<Mtx*, MtxF> values;
static Mtx storage[256];
static size_t used, lastAllocation;
static int planFlag, failure, postCount;
static void** target;
static bool nested, idleMode, rootMode;
static bool sourceWristMode;
static bool springMode;
static bool npcMode, npcTransform;
#ifndef PLAYER_SKIN_MM
static bool npcLegacy;
#endif
static int idleArmCount;
static PlayState* activePlay;
static void** nestedSkeleton;
static Vec3s* activeJoints;
static std::vector<Gfx*> commands;
static std::vector<uintptr_t> segments;
static Gfx rigid[1], weighted[1], equipment[1], prop[1];
static Gfx openAlias[1], idleRigid[1], idleWeighted[1];
extern "C" {
#ifdef PLAYER_SKIN_MM
void SkelAnime_DrawFlexLodWithXlu(PlayState*, void**, Vec3s*, s32, OverrideLimbDrawFlex, PostLimbDrawFlex, Actor*, s32);
#else
void SkelAnime_DrawFlexLodWithXlu(PlayState*, void**, Vec3s*, s32, OverrideLimbDrawOpa, PostLimbDrawOpa, void*, s32);
// This fixture draws synthetic limbs with its own post callback.
void Player_PostLimbDrawGameplay(PlayState*, s32, Gfx**, Vec3s*, void*) { assert(false); }
void Player_CaptureDrawnSwordAura(PlayState*, Player*, Gfx*) { assert(false); }
const void* NativeNpcPose_GetSkinPlan(void**, s32) { return npcLegacy ? &npcLegacy : nullptr; }
s32 NativeNpcPose_SkinMatrixCount(const void* plan) { return plan ? 1 : 0; }
void NativeNpcPose_BlendSkinMatrix(const void* plan, s32 index, const MtxF* native, MtxF* out) {
    assert(plan == &npcLegacy && index == 0);
    *out = native[0];
}
float NativeNpcPose_GetDrawScale(void**) { return 1; }
#endif
void PlayerFlexSkin_LoadSeasonalIdle(PlayState*, const void* actor, void** skeleton, Vec3s*, SeasonalIdleDraw* out) {
    if (!idleMode || !actor || skeleton != target)
        return;
    out->ordinary[0][2] = openAlias;
    if (sourceWristMode)
        return;
    out->active = true;
    out->rotations[0].x = 120;
    out->rotations[2].x = 80;
    out->rotations[5].x = -60;
    out->rigid[0] = idleRigid;
    out->weighted[0] = idleWeighted;
}
bool PlayerFlexSkin_LoadSeasonalRoot(PlayState*, const void* actor, void** skeleton, const Vec3s*, Vec3f* anchor) {
    if (!rootMode || !actor || skeleton != target)
        return false;
    *anchor = {0, 2490, 0};
    return true;
}
const void* PlayerFlexSkin_GetPlan(void** skeleton, s32 count) {
    return planFlag && skeleton == target && count == (idleMode ? 4 : 2) ? &planFlag : nullptr;
}
s32 PlayerFlexSkin_MatrixCount(const void* plan) { return plan ? 1 : 0; }
Gfx* PlayerFlexSkin_SelectLimb(const void* plan, s32, Gfx* selected, Gfx* original) {
    return plan && selected && selected == original ? weighted : selected;
}
const void* NpcFlexSkin_GetPlan(void** skeleton, s32 count, const char* path) {
    return npcMode && skeleton == target && count == 2 && std::strcmp(path, "objects/test/Skel") == 0
               ? &npcMode : nullptr;
}
bool NpcFlexSkin_PrepareSprings(const void* plan, PlayState*, const Actor* actor, const MtxF* native, Vec3f* offsets) {
    if (!plan || !springMode)
        return false;
    assert(actor && native[0].yw == 210.f && native[1].yw == 230.f);
    assert(native[0].xw == (npcTransform ? 150.f : 100.f) && native[1].xw == 100.f);
    offsets[0] = {0, 2, 0};
    return true;
}
bool PlayerFlexSkin_PrepareSprings(const void* plan, PlayState*, const void*, const Vec3s*, const MtxF* native,
                                  Vec3f* offsets) {
    if (!plan || !springMode)
        return false;
    assert(native && native[0].yw == 210.f && native[1].yw == 230.f);
    offsets[0] = {0, 2, 0};
    return true;
}
void* PlayerFlexSkin_PrepareSource(const void*, PlayState*, const void*, const Vec3s*, const MtxF*, const Vec3f*) { return nullptr; }
Gfx* PlayerFlexSkin_SourceLimb(const void*, void*, Gfx*) { return nullptr; }
bool PlayerFlexSkin_HasSourceWrist(const void* plan, s32 limb) { return sourceWristMode && plan && limb == 16; }
f32 PlayerFlexSkin_SeasonalGroundOffset(struct PlayState* play, void** skeleton, const Vec3s* joints,
                                        const Vec3f* position) { return 0.0f; }
void PlayerFlexSkin_BlendMatrix(const void*, s32 index, const MtxF* native, MtxF* out, const Vec3f* offsets) {
    assert(index == 0);
    PlayerFlexSkin::Plan plan;
    plan.inverse.resize(2);
    for (auto& matrix : plan.inverse) matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1;
    plan.blends.push_back({0, 1, 8});
    if (failure == 1 || failure == 5) plan.inverse[0][0] = 1e7f;
    if (failure == 2) plan.inverse[0][0] = std::numeric_limits<float>::quiet_NaN();
    PlayerFlexSkin::Matrix matrices[2];
    std::memcpy(matrices[0].data(), &native[0].xx, sizeof(MtxF));
    std::memcpy(matrices[1].data(), &native[1].xx, sizeof(MtxF));
    auto result = PlayerFlexSkin::Blend(plan, 0, matrices);
    std::memcpy(&out->xx, result.data(), sizeof(MtxF));
    if (offsets)
        out->yw += offsets[0].y;
}
void* Graph_Alloc(GraphicsContext*, size_t size) {
    assert(size % sizeof(Mtx) == 0 && used + size / sizeof(Mtx) <= 256);
    lastAllocation = size;
    auto* result = &storage[used]; used += size / sizeof(Mtx); return result;
}
#ifdef PLAYER_SKIN_MM
void Graph_OpenDisps(Gfx**, Gfx*, GraphicsContext*, const char*, s32) {}
void Graph_CloseDisps(Gfx**, Gfx*, GraphicsContext*, const char*, s32) {}
#else
void Graph_OpenDisps(Gfx**, GraphicsContext*, const char*, s32) {}
void Graph_CloseDisps(Gfx**, GraphicsContext*, const char*, s32) {}
#endif
void gSPSegment(void*, int segment, uintptr_t address) { assert(segment == 13); segments.push_back(address); }
void gSPDisplayList(Gfx* command, Gfx* display) {
    command->words.w1 = reinterpret_cast<uintptr_t>(display); commands.push_back(command);
}
void FrameInterpolation_RecordOpenChild(const void*, int) {}
void FrameInterpolation_RecordCloseChild(void) {}
void Matrix_Push(void) { stack.push_back(current); }
void Matrix_Pop(void) { assert(!stack.empty()); current = stack.back(); stack.pop_back(); }
void Matrix_Put(MtxF* matrix) { current = *matrix; }
void Matrix_TranslateRotateZYX(Vec3f* pos, Vec3s* rot) {
    assert(rot->y == 0 && rot->z == 0);
    if (idleMode && rot->x != 0) {
        assert(rot->x == -60 || rot->x == 80 || rot->x == 120);
        ++idleArmCount;
    } else {
        assert(rot->x == 0);
    }
    current.xw += pos->x; current.yw += pos->y; current.zw += pos->z;
}
#ifdef PLAYER_SKIN_MM
void Matrix_Scale(f32, f32, f32, MatrixMode) { assert(false); }
#else
void Matrix_Scale(f32, f32, f32, u8) { assert(false); }
#endif
void Matrix_MtxToMtxF(Mtx* matrix, MtxF* out) { assert(values.contains(matrix)); *out = values.at(matrix); }
#ifdef PLAYER_SKIN_MM
Mtx* Matrix_ToMtx(Mtx* matrix) {
#else
Mtx* Matrix_ToMtx(Mtx* matrix, char*, s32) {
#endif
    // If a bad extra matrix reaches native packing the safety guard failed.
    assert(std::isfinite(current.xw) && std::abs(current.xw) <= 32768);
    values[matrix] = current; return matrix;
}
int32_t CVarGetInteger(const char*, int32_t fallback) { return fallback; }
void osSyncPrintfUnused(const char*, ...) {}
void lusprintf(const char*, int32_t, int32_t, const char*, ...) {}
#ifndef PLAYER_SKIN_MM
s32 osRecvMesg(OSMesgQueue*, OSMesg*, s32) { assert(false); return 0; }
#else
void* Lib_SegmentedToVirtual(void* pointer) { return pointer; }
#endif
f32 Math_SinS(s16) { assert(false); return 0; }
f32 Math_CosS(s16) { assert(false); return 0; }
}

#ifdef PLAYER_SKIN_MM
static s32 Override(PlayState*, s32 index, Gfx** dl, Vec3f* position, Vec3s*, Actor* actor) {
#else
static s32 Override(PlayState*, s32 index, Gfx** dl, Vec3f* position, Vec3s*, void* actor) {
#endif
    if (index == 1 && rootMode) {
        const Vec3s base{-57, 3377, 0};
        position->x *= .64f; position->y *= .64f; position->z *= .64f;
        PlayerFlexSkin_ApplySeasonalRoot(position, &base, .64f, .64f);
        assert(std::abs(position->y - (actor ? 2506.f : 2177.28f)) < .001f);
    }
    if (idleMode && index == 16)
        *dl = failure == 3 ? equipment : openAlias;
    if (index == 2 && (failure == 3 || failure == 5)) *dl = equipment;
    if (index == 2 && failure == 4) *dl = nullptr;
    return false;
}
#ifdef PLAYER_SKIN_MM
static void Post(PlayState*, s32 index, Gfx**, Gfx**, Vec3s*, Actor*) {
#else
static void Post(PlayState*, s32 index, Gfx**, Vec3s*, void*) {
#endif
    ++postCount;
    if (nested && index == 1)
        SkelAnime_DrawFlexLodWithXlu(activePlay, nestedSkeleton, activeJoints, 2, nullptr, nullptr, nullptr, 0);
}

#ifdef PLAYER_SKIN_MM
using NpcDrawArg = Actor*;
static void NpcTransform(PlayState*, s32 index, Actor*) {
    if (index == 1)
        current.xw += 50;
}
#else
using NpcDrawArg = void*;
#endif

static void NpcPostDirect(PlayState*, s32 index, Gfx** original, Vec3s*, NpcDrawArg actor, Gfx** commands) {
    assert(actor && *original == rigid);
    assert(current.xw == 100.f && current.yw == (index == 1 ? 210.f : 230.f));
    ++postCount;
    if (index == 2)
        gSPDisplayList((*commands)++, prop);
}

static void NpcPostOpa(PlayState* play, s32 index, Gfx** original, Vec3s* rotation, NpcDrawArg actor) {
    NpcPostDirect(play, index, original, rotation, actor, &play->state.gfxCtx->polyOpa.p);
}

static void CheckNpcDraw() {
    enum Case {
        Opaque, Disabled, NoPlan, InvalidMatrix, NoRoom, Translucent, NoTranslucentRoom, Equipment,
#ifdef PLAYER_SKIN_MM
        Transformed,
#else
        LegacySkin,
#endif
    };
    PlayState play{};
    GraphicsContext gfx{};
    alignas(16) Gfx opa[512]{}, xlu[128]{};
    StandardLimb root{{0, 0, 0}, 1, LIMB_DONE, rigid};
    StandardLimb child{{0, 20, 0}, LIMB_DONE, LIMB_DONE, rigid};
    void* skeleton[2]{&root, &child};
    Vec3s joints[3]{{0, 10, 0}, {}, {}};
    Actor keeper{};
    play.state.gfxCtx = &gfx;
    target = skeleton;
    for (Case test : { Opaque, Disabled, NoPlan, InvalidMatrix, NoRoom, Translucent, NoTranslucentRoom, Equipment,
#ifdef PLAYER_SKIN_MM
                       Transformed,
#else
                       LegacySkin,
#endif
                     }) {
        current = {};
        current.xx = current.yy = current.zz = current.ww = 1.f;
        current.xw = 100.f;
        current.yw = 200.f;
        const MtxF before = current;
        values.clear(); commands.clear(); segments.clear(); used = 0; postCount = 0;
        gfx.polyOpa.p = opa; gfx.polyOpa.d = opa + 512;
        gfx.polyXlu.p = xlu; gfx.polyXlu.d = xlu + 128;
        npcMode = test != NoPlan;
        springMode = test != Disabled;
        failure = test == InvalidMatrix ? 1 : test == Equipment ? 3 : 0;
        if (test == NoRoom)
            gfx.polyOpa.d = opa + 2 * sizeof(Mtx) / sizeof(Gfx) + 8;
        if (test == NoTranslucentRoom)
            gfx.polyXlu.d = xlu + 8;
#ifdef PLAYER_SKIN_MM
        npcTransform = test == Transformed;
#else
        npcLegacy = test == LegacySkin;
#endif
        const bool direct = test == Translucent || test == NoTranslucentRoom;
        if (direct) {
            gfx.polyXlu.p = SkelAnime_DrawFlexWithNpcSkin(&play, skeleton, joints, 2, nullptr, NpcPostDirect, &keeper,
                                                          gfx.polyXlu.p, "objects/test/Skel");
#ifdef PLAYER_SKIN_MM
        } else if (npcTransform) {
            SkelAnime_DrawTransformFlexOpaWithNpcSkin(&play, skeleton, joints, 2, nullptr, NpcPostOpa, NpcTransform,
                                                      &keeper, "objects/test/Skel");
#endif
        } else {
            SkelAnime_DrawFlexOpaWithNpcSkin(&play, skeleton, joints, 2, Override, NpcPostOpa, &keeper,
                                            "objects/test/Skel");
        }
        assert(segments.size() == 1 && postCount == 2);
        assert(stack.empty() && std::memcmp(&current, &before, sizeof(current)) == 0);
        auto* matrixBase = reinterpret_cast<Mtx*>(segments[0]);
        const bool useLegacy =
#ifdef PLAYER_SKIN_MM
            false;
#else
            npcLegacy;
#endif
        const bool useWeighted = test != NoPlan && test != InvalidMatrix && test != NoRoom &&
                                 test != NoTranslucentRoom && !useLegacy;
        assert(values.size() == (useWeighted || useLegacy ? 3 : 2));
        assert(values.at(matrixBase + 1).yw == 230.f);
        if (useWeighted)
            assert(values.at(matrixBase + 2).yw == (springMode ? 222.f : 220.f));
        if (useLegacy)
            assert(values.at(matrixBase + 2).yw == 210.f);
        Gfx* start = direct ? xlu : opa;
        Gfx* end = direct ? gfx.polyXlu.p : gfx.polyOpa.p;
        int weightedCount = 0;
        for (Gfx* draw = start; draw < end; ++draw) {
            if (draw->words.w1 == reinterpret_cast<uintptr_t>(weighted)) {
                Mtx* original = matrixBase + weightedCount++;
                assert((draw + 1)->words.w1 == reinterpret_cast<uintptr_t>(original));
            }
        }
        assert(weightedCount == (useWeighted ? test == Equipment ? 1 : 2 : 0));
        assert((end - 1)->words.w1 == reinterpret_cast<uintptr_t>(prop));
        if (useWeighted && test != Equipment)
            assert((end - 2)->words.w1 == reinterpret_cast<uintptr_t>(matrixBase + 1));
    }
    std::puts("PASS NPC Standard Flex: native callbacks, prop matrix restore, direct XLU, static and guarded fallbacks");
}

int main() {
    PlayState play{}; GraphicsContext gfx{}; Gfx opa[4096]{}, xlu[128]{};
    LodLimb root{{0, 0, 0}, 1, LIMB_DONE, {rigid, rigid}};
    LodLimb child{{0, 20, 0}, LIMB_DONE, LIMB_DONE, {rigid, rigid}};
    void* skeleton[2]{&root, &child}; void* other[2]{&root, &child};
    Vec3s joints[3]{{0, 10, 0}, {}, {}};
    target = skeleton; nestedSkeleton = other; activeJoints = joints; activePlay = &play;
    play.state.gfxCtx = &gfx;
    for (int test = 0; test < 10; ++test) {
        current = {}; current.xx = current.yy = current.zz = current.ww = 1;
        current.xw = 100; current.yw = 200;
        const MtxF before = current;
        values.clear(); commands.clear(); segments.clear(); used = 0; postCount = 0; stack.clear();
        gfx.polyOpa.p = opa; gfx.polyOpa.d = opa + 4096;
        gfx.polyXlu.p = xlu; gfx.polyXlu.d = xlu + 128;
        planFlag = test != 0;
        failure = test == 7 ? 1 : test == 8 ? 5 : test <= 4 ? test : 0;
        nested = test == 6 || test == 7;
        springMode = test == 9;
        if (test == 5) gfx.polyOpa.d = opa + (2 * sizeof(Mtx) + 32 * sizeof(Gfx)) / sizeof(Gfx);
        const uintptr_t initialTail = reinterpret_cast<uintptr_t>(gfx.polyOpa.d);
        SkelAnime_DrawFlexLodWithXlu(&play, skeleton, joints, 2, Override, Post, nullptr, 0);
        assert(stack.empty() && std::memcmp(&current, &before, sizeof(current)) == 0 && postCount == 2);
        assert(segments.size() == (nested ? 4 : 2));
#ifdef PLAYER_SKIN_MM
        used = (initialTail - reinterpret_cast<uintptr_t>(gfx.polyOpa.d)) / sizeof(Mtx);
        const size_t outerCount = test == 0 || test == 5 ? 2 : 3;
        assert(segments[0] == initialTail - outerCount * sizeof(Mtx) && segments[0] == segments[1]);
        if (nested) assert(segments[2] == initialTail - 5 * sizeof(Mtx) && segments[2] == segments[3]);
#else
        assert(segments[0] == reinterpret_cast<uintptr_t>(&storage[0]) && segments[0] == segments[1]);
        if (nested) assert(segments[2] == reinterpret_cast<uintptr_t>(&storage[3]) && segments[2] == segments[3]);
#endif
        int visibleWeighted = 0, visibleEquipment = 0, visibleRigid = 0;
        for (Gfx* command = opa; command < gfx.polyOpa.p; ++command) {
            visibleWeighted += command->words.w1 == reinterpret_cast<uintptr_t>(weighted);
            visibleEquipment += command->words.w1 == reinterpret_cast<uintptr_t>(equipment);
            visibleRigid += command->words.w1 == reinterpret_cast<uintptr_t>(rigid);
        }
        if (test == 0 || test == 1 || test == 2 || test == 5 || test == 7 || test == 8) assert(visibleWeighted == 0);
        else if (test == 3 || test == 4) assert(visibleWeighted == 1);
        else assert(visibleWeighted == 2);
        if (test == 3 || test == 8) assert(visibleEquipment == 1);
        if (test == 0 || test == 5) assert(used == 2);
        if (test == 1 || test == 2) assert(visibleRigid == 2);
        if (nested) assert(visibleRigid == (test == 7 ? 4 : 2) && used == 5);
        if (test == 6) {
            assert(std::abs(values.at(reinterpret_cast<Mtx*>(segments[0]) + 2).yw - 220.f) < 1e-5);
            // Repeat a nested draw with a bad palette: only this frame's
            // weighted commands roll back; the nested rigid body stays intact.
            failure = 1;
        }
        if (springMode) {
            auto* matrixBase = reinterpret_cast<Mtx*>(segments[0]);
            assert(values.at(matrixBase + 2).yw == 222.f);
            assert(values.at(matrixBase + 1).yw == 230.f);
        }
    }
    springMode = false;
    LodLimb shoulder{{0, 20, 0}, 15, LIMB_DONE, {rigid, rigid}};
    LodLimb left{{-10, 0, 0}, LIMB_DONE, 18, {rigid, rigid}};
    LodLimb right{{10, 0, 0}, LIMB_DONE, LIMB_DONE, {rigid, rigid}};
    root.child = 13;
    void* fall[21]{}; fall[0] = &root; fall[13] = &shoulder; fall[15] = &left; fall[18] = &right;
    Vec3s fallJoints[22]{{-57, 3402, 10}};
    Actor player{};
    target = fall; idleMode = true; nested = false;
    for (int test=0; test<5; ++test) {
        rootMode = test == 0 || test == 4;
        idleArmCount = 0;
        commands.clear(); values.clear(); segments.clear(); used = 0;
        gfx.polyOpa.p = opa; gfx.polyOpa.d = opa + 4096;
        gfx.polyXlu.p = xlu; gfx.polyXlu.d = xlu + 128;
        planFlag = test != 1;
        failure = test == 2 ? 1 : test == 3 ? 3 : 0;
        SkelAnime_DrawFlexLodWithXlu(&play, fall, fallJoints, 4, Override, nullptr, test == 4 ? nullptr : &player, 0);
        assert(fallJoints[14].x == 0 && fallJoints[16].x == 0 && fallJoints[19].x == 0);
        assert(idleArmCount == (test == 4 ? 0 : 3));
        int hits = 0;
        Gfx* expected = test == 0 ? idleWeighted : test == 3 ? equipment : test == 4 ? openAlias : idleRigid;
        for (Gfx* command = opa; command < gfx.polyOpa.p; ++command)
            hits += command->words.w1 == reinterpret_cast<uintptr_t>(expected);
        assert(hits == 1);
    }
    std::puts("PASS seasonal free idle: draw-local rotations, native/rigid hand selection, rollback, equipment priority and no remote spill");
    sourceWristMode = true;
    rootMode = false;
    for (int test = 0; test < 4; ++test) {
        commands.clear(); values.clear(); segments.clear(); used = 0;
        gfx.polyOpa.p = opa; gfx.polyOpa.d = opa + 4096;
        gfx.polyXlu.p = xlu; gfx.polyXlu.d = xlu + 128;
        planFlag = test != 1;
        failure = test == 2 ? 1 : test == 3 ? 3 : 0;
        SkelAnime_DrawFlexLodWithXlu(&play, fall, fallJoints, 4, Override, nullptr, &player, 0);
        const auto expected = test == 0 ? weighted : test == 1 ? openAlias : test == 2 ? rigid : equipment;
        // The four queued limb draws are root, shoulder, left hand and right hand.
        assert(commands[2]->words.w1 == reinterpret_cast<uintptr_t>(expected));
    }
    sourceWristMode = false;
    std::puts("PASS seasonal wrists: open alias uses continuous skinning with rigid rollback and equipment priority");
    std::puts("PASS native player FlexLOD: palette slots, callback/pose preservation, opaque+XLU binding, arena fallback, packing rollback, nested scope");
    idleMode = rootMode = false;
    CheckNpcDraw();
}
