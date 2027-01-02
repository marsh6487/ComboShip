/* Actual extracted native presentation, echo scope and adult rig callbacks.
 * Minimal stand-ins capture emitted commands and prevent silent child-rig
 * substitutions. This is not a GPU or linked-engine runtime fixture. */
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstddef>
using u8 = uint8_t;
using s16 = int16_t;
using s32 = int32_t;
using f32 = float;
using Gfx = int;
struct Vec3f { f32 x, y, z; };
struct Vec3s { s16 x, y, z; };
struct Mtx { int bytes[16]; };
struct MtxF { float xx,xy,xz,xw,yx,yy,yz,yw,zx,zy,zz,zw,ww; };
struct List { Gfx* p; Gfx* d; };
struct GraphicsContext { List polyOpa, polyXlu; };
struct PlayState;
struct Actor { struct { f32 y; } scale; struct { Vec3s rot; int face; } shape; struct { Vec3f pos; } world; };
enum { PLAYER_FORM_HUMAN = 4, PLAYER_FORM_MAX = 5, PLAYER_LIMB_ROOT = 1, PLAYER_LIMB_MAX = 22,
       PLAYER_FACE_MAX = 8, PLAYER_EYES_MAX = 8, PLAYER_EYES_OPEN = 0, PLAYER_MOUTH_MAX = 4,
       ANIM_FLAG_4 = 4, ANIM_FLAG_1 = 1, ANIM_FLAG_UPDATE_Y = 2, CUSTOM_FORM_NONE = 0 };
struct Player {
    Actor actor;
    int transformation;
    struct { u8 limbCount; Vec3s* jointTable; void** skeleton; int movementFlags; Vec3s baseTransl; } skelAnime;
    struct Age { f32 unk_08; }* ageProperties;
    f32 unk_AB8;
};
struct PlayState { Player* player; struct { GraphicsContext* gfxCtx; } state; };
struct SkeletonHeader { void** segment; u8 limbCount; };
struct FlexSkeletonHeader { SkeletonHeader sh; u8 dListCount; };
using OverrideLimbDrawFlex = s32 (*)(PlayState*, s32, Gfx**, Vec3f*, Vec3s*, Actor*);
#include "medallion_scope.h"
#include "combo/render/MedallionCosmeticDraw.h"
#include "combo/render/PyrebornMaterial.h"
#include "combo/render/NightstalkerMaterial.h"
#include "combo/render/ZephyrMaterial.h"
#include "combo/render/SoulweaverMaterial.h"
#define MEDALLION_EYES_OPA 0x100
#define MEDALLION_EYES_XLU 0x200
#define gSPHydromancerMaterial(pkt, mode) (*(pkt) = (mode))
#define gSPModelOpacityPush(pkt, opacity) (*(pkt) = (0x400 | (opacity)))
#define gSPModelOpacityPop(pkt) (*(pkt) = 0x500)
#define gSPSegment(pkt, segment, value) (*(pkt) = ((segment) << 16) | (value))
#define gSPClearGeometryMode(pkt, flags) (*(pkt) = 0x600)
#define G_CULL_BOTH 1
#define OPEN_DISPS(ctx) { GraphicsContext* fixtureGfx = (ctx); Gfx*& opa = fixtureGfx->polyOpa.p; Gfx*& xlu = fixtureGfx->polyXlu.p
#define CLOSE_DISPS(ctx) (void)(ctx); }
#define POLY_OPA_DISP opa
#define POLY_XLU_DISP xlu
#define GET_PLAYER(play) ((play)->player)
#define GET_EYE_INDEX_FROM_JOINT_TABLE(joints) ((joints)[0].x)
#define GET_MOUTH_INDEX_FROM_JOINT_TABLE(joints) ((joints)[0].y)
#define Lib_SegmentedToVirtual(value) (value)

static unsigned active, ready, appearance, cosmeticFlags;
static int transformed, mario, customForm, nightPhase, soulOpacity = 87, echoValid = 1;
static int calls[7], localBodySeen[7];
static struct { u8 medallionCosmeticFlags; } save;
static auto Nei_Save() { save.medallionCosmeticFlags = cosmeticFlags; return &save; }
static int CustomForms_ActiveForm() { return customForm; }
static int TransformMasks_IsTransformedAny() { return transformed; }
static int Sm64Mario_IsReady() { return mario; }
static int MedallionCosmeticAppearance(PlayState*, Player*) { return appearance; }
static int Hydromancer_IsActive(Player*) { return (active & 1) != 0; }
static int HydroBodyReady(Player*) { return (ready & 1) != 0; }
#define FORM(name, bit) \
  static int name##Active(Player*) { return (active & (1u<<(bit))) != 0; } \
  static int name##BodyReady(Player*) { return (ready & (1u<<(bit))) != 0; }
FORM(Luminary, 1)
FORM(Soulweaver, 2)
FORM(Zephyr, 3)
FORM(Nightstalker, 4)
FORM(Pyreborn, 5)
static int NightstalkerMaterialPhase(Player*) { return nightPhase; }
static u8 SoulweaverBodyOpacity(Player*) { return soulOpacity; }
static int LuminaryEchoTarget(Player*, Vec3f* t) { *t = {20, 30, 40}; return echoValid; }
static int SoulweaverEchoTarget(Player*, Vec3f* t, s16* yaw, u8* opacity) {
    *t = {20,30,40}; *yaw = 0x4000; *opacity = 111; return echoValid;
}
#define DRAW(name, bit) static void name##Draw(PlayState*, Player*, int local) { ++calls[bit]; localBodySeen[bit]=local; }
DRAW(Hydro, 0)
DRAW(Luminary, 1)
DRAW(Soulweaver, 2)
DRAW(Zephyr, 3)
DRAW(Nightstalker, 4)
DRAW(Pyreborn, 5)
DRAW(MedallionLighting_, 6)

static MtxF matrix;
static int pushDepth, records, draws, seasonalRootCalls, rootTransformCalls, soulPoseCalls;
static void** expectedSelected;
static Vec3s* expectedLiveJoints;
static int expectedDLCount;
static Player* localPlayer;
static const FlexSkeletonHeader* sSkel;
static const void* PlayerFlexSkin_GetPlan(void** rig, s32 count) {
    assert(rig == expectedSelected && count == expectedDLCount); return nullptr;
}
static s32 PlayerFlexSkin_MatrixCount(const void*) { return 0; }
static bool PlayerFlexSkin_LoadSeasonalRoot(PlayState*, const void* p, void** rig, const Vec3s* joints, Vec3f* anchor) {
    assert(p == localPlayer && rig == expectedSelected && joints == expectedLiveJoints);
    ++seasonalRootCalls; *anchor={7,8,9}; return true;
}
static void AdultLink_ApplyRootTransform(s32 limb, Vec3f* pos) { assert(limb == PLAYER_LIMB_ROOT); ++rootTransformCalls; pos->y-=2; }
extern "C" void Soulweaver_PoseArm(Player* p,int,Vec3s* rot) { assert(p==localPlayer); ++soulPoseCalls; rot->x=99; }
static void Matrix_Get(MtxF* m) { *m=matrix; }
static MtxF saved;
static void Matrix_Push() { saved=matrix; ++pushDepth; }
static void Matrix_Pop() { --pushDepth; matrix=saved; }
static void Matrix_Put(const MtxF* m) { matrix=*m; }
static f32 Math_CosS(s16 a) { return std::cos(a*3.14159265358979323846/32768); }
static f32 Math_SinS(s16 a) { return std::sin(a*3.14159265358979323846/32768); }
static void FrameInterpolation_RecordOpenChild(const void*, int) { ++records; }
static void FrameInterpolation_RecordCloseChild() { --records; }
static void Gfx_SetupDL25_Opa(GraphicsContext*) {}
static void Gfx_SetupDL25_Xlu(GraphicsContext*) {}
struct Face { int eyeIndex, mouthIndex; };
static Face sPlayerFaces[PLAYER_FACE_MAX];
static int sPlayerEyesTextures[PLAYER_FORM_MAX][PLAYER_EYES_MAX];
static int sPlayerMouthTextures[PLAYER_FORM_MAX][PLAYER_MOUTH_MAX];
static void SkelAnime_DrawFlexLodWithXlu(PlayState* play, void** skel, Vec3s* joints, int dlCount,
                                        OverrideLimbDrawFlex callback, void* post, Actor* actor, int lod) {
    assert(skel == expectedSelected && joints != expectedLiveJoints && dlCount == expectedDLCount);
    assert(joints[0].x==expectedLiveJoints[0].x && joints[0].y==expectedLiveJoints[0].y);
    assert(!post && !lod && actor==&localPlayer->actor && callback);
    assert(matrix.xw==20 && matrix.yw==32 && matrix.zw==40);
    Vec3f pos={10,10,10}; Vec3s rot={0,0,0}; Gfx* dl=nullptr;
    callback(play, PLAYER_LIMB_ROOT, &dl, &pos, &rot, actor);
    assert(pos.x==16 && pos.y==12 && pos.z==16); // age root, live seasonal anchor, adult drop
    joints[0].x=123; // test only: real player joint table must remain untouched
    ++draws;
}
static int stoneEnabled, stoneBegins, stoneEnds, stoneDraws;
#define SPIRITUAL_STONE_VFX_MM_CVAR "stone_mm"
static int SpiritualStoneVfx_WantsCaustics(PlayState*, Player*, const char*, int visible) { return stoneEnabled && visible; }
static void SpiritualStoneVfx_BeginCaustics(PlayState*, int enabled) { stoneBegins += !!enabled; }
static void SpiritualStoneVfx_EndCaustics(PlayState*, int enabled) { stoneEnds += !!enabled; }
static void SpiritualStoneVfx_Draw(PlayState*, Player*, void (*)(GraphicsContext*), const char*, int visible) { stoneDraws += !!(visible && stoneEnabled); }
static f32 AdultLink_GetItemPresentationHeight() { return 68.f; }
static Mtx* SkinMatrix_MtxFToNewMtx(GraphicsContext*, MtxF* src) {
    static Mtx root;
    assert(src->xx==68 && src->yy==68 && src->zz==68 && src->ww==1);
    assert(src->xw==1 && src->yw==2 && src->zw==3);
    return &root;
}
#define gSPMatrix(pkt, root, flags) (*(pkt)=0x810)
#define gSPPopMatrix(pkt, flags) (*(pkt)=0x811)
#include "combo/render/MedallionFrame.h"
#include "native_extracted.inc"
#include "adult_callbacks.inc"
#include "echo_extracted.inc"

int main() {
    Player local{}, remote{}; Player::Age age{1.0f};
    local.actor.scale.y = remote.actor.scale.y = 1;
    local.transformation = remote.transformation = PLAYER_FORM_HUMAN;
    local.actor.world.pos={1,2,3}; local.actor.shape.rot.y=0;
    local.ageProperties=&age; local.unk_AB8=2;
    Vec3s joints[PLAYER_LIMB_MAX]{}; joints[0]={2,1,0};
    local.skelAnime={PLAYER_LIMB_MAX,joints,nullptr,0,{1,2,3}};
    localPlayer=&local; expectedLiveJoints=joints;
    Gfx opaBuf[4096]{}, xluBuf[4096]{};
    GraphicsContext gfx{{opaBuf,opaBuf+4096},{xluBuf,xluBuf+4096}};
    PlayState play{&local,{&gfx}};
    AdultMedallionDrawScope scope{};
    const int materials[]={0,1,2,3,5,6,10};
    for(unsigned a=0;a<64;++a) for(unsigned r=0;r<64;++r) {
        active=a; ready=r; appearance=1; cosmeticFlags=3;
        Player_AdultMedallionResolve(&play,&local,1,&scope);
        int selected=0;
        for(int i=1;i<=6;++i)if(a&(1u<<(i-1))) selected=i;
        const int expected=selected?(r&(1u<<(selected-1))?materials[selected]:0):1;
        assert(scope.bodyMaterial==expected);
        assert(scope.cosmeticFlags==(selected?0:3));
        assert(scope.eligible&&scope.localBody);
        assert(scope.echoMaterial==(expected==2?2:expected==3?4:0));
        Player_AdultMedallionResolve(&play,&local,0,&scope);
        assert(scope.eligible && !scope.localBody && !scope.bodyMaterial && !scope.echoMaterial);
    }
    active=0; ready=0;
    for(appearance=0;appearance<=6;++appearance) for(cosmeticFlags=0;cosmeticFlags<4;++cosmeticFlags) {
        gfx.polyOpa.p=opaBuf; gfx.polyXlu.p=xluBuf;
        memset(calls,0,sizeof(calls));
        Player_AdultMedallionResolve(&play,&local,1,&scope);
        assert(scope.bodyMaterial==materials[appearance]);
        Player_AdultMedallionPush(&play,&scope);
        Player_AdultMedallionFinish(&play,&local,&scope);
        int opaTag=(cosmeticFlags&1)?0:0x100;
        int xluTag=(cosmeticFlags&1)?0:0x200;
        if(appearance) {
            assert(gfx.polyOpa.p==opaBuf+5 && gfx.polyXlu.p==xluBuf+5);
            assert(opaBuf[0]==0x810 && opaBuf[1]==0x800 && opaBuf[2]==0x811);
            assert(xluBuf[0]==0x810 && xluBuf[1]==0x800 && xluBuf[2]==0x811);
            assert(opaBuf[3]==(opaTag|materials[appearance]) && opaBuf[4]==opaTag);
            assert(xluBuf[3]==(xluTag|materials[appearance]) && xluBuf[4]==xluTag);
        } else assert(gfx.polyOpa.p==opaBuf && gfx.polyXlu.p==xluBuf);
        for (int i = 0; i < 7; ++i)
          assert(calls[i] == 1 && localBodySeen[i] == 1);
    }
    Player_AdultMedallionResolve(&play,&remote,1,&scope); assert(!scope.eligible);
    customForm=1; Player_AdultMedallionResolve(&play,&local,1,&scope); assert(!scope.eligible); customForm=0;
    transformed=1; Player_AdultMedallionResolve(&play,&local,1,&scope); assert(!scope.eligible); transformed=0;
    mario=1; Player_AdultMedallionResolve(&play,&local,1,&scope); assert(!scope.eligible); mario=0;
    local.transformation=0; Player_AdultMedallionResolve(&play,&local,1,&scope); assert(!scope.eligible);
    local.transformation=PLAYER_FORM_HUMAN;
    active=ready=16;
    for(nightPhase=0;nightPhase<5;++nightPhase) {
        Player_AdultMedallionResolve(&play,&local,1,&scope);
        assert(scope.bodyMaterial==(nightPhase<=3?6+nightPhase:6));
    }
    active=ready=4;
    Player_AdultMedallionResolve(&play,&local,1,&scope);
    gfx.polyOpa.p=opaBuf;gfx.polyXlu.p=xluBuf;
    Player_AdultMedallionPush(&play,&scope);
    Player_AdultMedallionFinish(&play,&local,&scope);
    assert(opaBuf[3]==0x103 && opaBuf[4]==(0x400|87) && opaBuf[5]==0x500 && opaBuf[6]==0x100);
    assert(xluBuf[3]==0x203 && xluBuf[4]==(0x400|87) && xluBuf[5]==0x500 && xluBuf[6]==0x200);
    gfx.polyOpa.p=opaBuf;gfx.polyXlu.p=xluBuf;
    memset(calls,0,sizeof(calls));
    Player_AdultMedallionResolve(&play,&local,0,&scope);
    Player_AdultMedallionPush(&play,&scope);
    Player_AdultMedallionFinish(&play,&local,&scope);
    assert(gfx.polyOpa.p==opaBuf && gfx.polyXlu.p==xluBuf);
    for (int i = 0; i < 7; ++i)
      assert(calls[i] == 1 && !localBodySeen[i]);

    // Stone caustic scope does not replace the active form. Hidden and first-person bodies cannot draw it.
    stoneEnabled=1;
    active=ready=1;
    gfx.polyOpa.p=opaBuf; gfx.polyXlu.p=xluBuf;
    Player_AdultMedallionResolve(&play,&local,1,&scope);
    assert(scope.stoneVisible && scope.stoneCaustics && scope.bodyMaterial==1);
    Player_AdultMedallionPush(&play,&scope);
    Player_AdultMedallionFinish(&play,&local,&scope);
    assert(stoneBegins==1 && stoneEnds==1 && stoneDraws==1);
    Player_AdultMedallionResolve(&play,&local,0,&scope);
    Player_AdultMedallionPush(&play,&scope);
    Player_AdultMedallionFinish(&play,&local,&scope);
    assert(stoneBegins==1 && stoneEnds==1 && stoneDraws==1);
    stoneEnabled=0;

    void* selectedRig[21]{};
    void* childRig[21]{};
    local.skelAnime.skeleton=childRig;
    FlexSkeletonHeader selected{{selectedRig,21},17};
    sSkel=&selected; expectedSelected=selectedRig; expectedDLCount=17;
    matrix.xx=matrix.yy=matrix.zz=1;matrix.xw=1;matrix.yw=4;matrix.zw=3;
    sPlayerEyesTextures[PLAYER_FORM_HUMAN][2]=40;
    sPlayerMouthTextures[PLAYER_FORM_HUMAN][1]=50;
    for (int i=1;i<=2;++i) {
        active=ready=1u<<i;
        gfx.polyOpa.p=opaBuf;gfx.polyXlu.p=xluBuf;
        Player_AdultMedallionResolve(&play,&local,1,&scope);
        int oldDraws=draws;
        Player_AdultMedallionDrawEcho(&play,&local,&selected,&scope,
            i==1?AdultLink_MedallionEchoLimb:AdultLink_SoulweaverEchoLimb);
        assert(draws==oldDraws+1 && !pushDepth && !records);
        assert(local.skelAnime.jointTable==joints && joints[0].x==2);
        assert(opaBuf[0]==(8<<16|40) && opaBuf[1]==(9<<16|50));
        assert(opaBuf[2]==(0x100|scope.echoMaterial));
        assert(opaBuf[3]==(0x400|scope.echoOpacity) && opaBuf[4]==0x500 && opaBuf[5]==0x100);
        assert(xluBuf[0]==(0x200|scope.echoMaterial) && xluBuf[1]==(0x400|scope.echoOpacity) &&
            xluBuf[2]==0x500 && xluBuf[3]==0x200);
        assert(matrix.xw==1 && matrix.yw==4 && matrix.zw==3);
    }
    assert(seasonalRootCalls==2 && rootTransformCalls==2 && soulPoseCalls==1);
    selected.sh.limbCount=20;
    Player_AdultMedallionDrawEcho(&play,&local,&selected,&scope,AdultLink_MedallionEchoLimb);
    assert(draws==2); // bad rig count is rejected
    std::puts("PASS real adult medallion descriptor, command scopes, first-person/effect routing, selected-rig echoes and pure root callbacks");
}
