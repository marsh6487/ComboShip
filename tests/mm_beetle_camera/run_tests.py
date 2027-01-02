#!/usr/bin/env python3
"""Exercise MM camera ownership, OoT/MM camera handoff, and Beetle steering.

Native game structs and Play create/status/clear/get code are compiled unchanged.
Camera initialization, status/mode requests, collision teardown, and audio use service doubles.
No scene/age rendering or live controller reproduction is claimed.
"""
from pathlib import Path
import subprocess, tempfile, os, argparse
ROOT=Path(__file__).resolve().parents[2]
p=argparse.ArgumentParser();p.add_argument('--ref');args=p.parse_args()
def read(path):
    return subprocess.check_output(['git','show',args.ref+':'+path],cwd=ROOT,text=True) if args.ref else (ROOT/path).read_text()
def block(src, marker):
    start=src.index(marker);opening=src.index('{',start);i=opening+1;depth=1
    while depth:
        depth+=(src[i]=='{')-(src[i]=='}');i+=1
    return src[start:i]
def beetle_state_declarations(source):
    # R19 added the first-tap draw queue immediately before collider state.
    # Extract it from both production hosts; do not fabricate a test-only
    # declaration that can drift from the runtime type or initializer.
    start = source.index("static u8 sBeetleColInitialized")
    pending = source.find("static u8 sBeetleDrawPending")
    if pending != -1:
        start = min(start, pending)
    declarations = source[start:source.index("static void Beetle_DropGrabbedActor", start)]
    if pending != -1:
        declarations += "\n#define TEST_BEETLE_DRAW_PENDING 1\n"
    return declarations

def handoff_support(host, source, native_play):
    mm = host == "mm"
    mode = "Camera_ChangeModeFlags" if mm else "Camera_RequestModeImpl"
    param = "Camera_SetViewParam" if mm else "Camera_SetParam"
    pose = "Play_SetCameraAtEyeUp" if mm else "Play_CameraSetAtEyeUp"
    view = "View_LookAt" if mm else "func_800AA358"
    native_camera = read(f"{host}/src/code/z_camera.c")
    native_view = read(f"{host}/src/code/z_view.c")
    native_player = read(f"{host}/src/code/z_player_lib.c")
    support = """
#include <math.h>
static int handoffs;
void FrameInterpolation_DontInterpolateCamera(void) { ++handoffs; }
f32 Math3D_Vec3f_DistXYZ(Vec3f* a, Vec3f* b) {
    return sqrtf(SQ(a->x - b->x) + SQ(a->y - b->y) + SQ(a->z - b->z));
}
"""
    support += f"s32 {mode}(Camera* camera, s16 mode, u8 force, bool sound) {{ camera->mode = mode; return 1; }}\n"
    if mm:
        support += "void CutsceneManager_SetCameraOwnershipProtection(s32 enabled) { assert(enabled); }\n"
    support += "\n".join((block(native_camera, f"s32 {param}("),
                           block(native_play, f"s32 {pose}("),
                           block(native_view, f"void {view}("),
                           block(native_player, "void Player_ReleaseLockOn(")))
    if "BeetleCameraHandoff.inc.h" in source:
        support += "\n".join((f"\n#define BEETLE_CHANGE_CAMERA_MODE {mode}",
                               f"#define BEETLE_SET_CAMERA_POSE {pose}",
                               f"#define BEETLE_SET_VIEW {view}",
                               read("combo/gameplay/BeetleCameraHandoff.inc.h")))
    else:
        support += "\nstatic void Beetle_CaptureCameraView(PlayState* play) {}\n"
    return support

handoff_fixture = r"""
static void CheckPostStowView(PlayState* play, Player* player, Camera* mainCam) {
    mainCam->at = (Vec3f){ 40, 80, 20 };
    mainCam->eye = (Vec3f){ 45, 100, -140 };
    mainCam->up = (Vec3f){ 0, 1, 0 };
    mainCam->fov = 62.0f;
    Beetle_CaptureCameraView(play);

    // Aim and flight use very different camera positions. Leave the last
    // Beetle eye in the View and the aim eye in the parked main camera.
    mainCam->eye = mainCam->eyeNext = (Vec3f){ 800, 900, 1000 };
    mainCam->at = (Vec3f){ 802, 910, 1110 };
    mainCam->mode = TEST_AIM_MODE;
    assert(Beetle_CreateSubCam(play));
    const s16 owned = beetleSubCamId;
    play->nextCamera = owned;
    play->view.eye = (Vec3f){ 3000, 400, 5000 };
    play->view.fovy = 40.0f;
    beetleActive = 1;
    beetleState = BEETLE_STATE_FLYING;
    static Actor remoteTarget;
    sBeetleTarget = &remoteTarget;
    player->focusActor = &remoteTarget;
    player->zTargetActiveTimer = 15;
    player->stateFlags2 |= PLAYER_STATE2_LOCK_ON_WITH_SWITCH;
    mainCam->target = &remoteTarget;

    Beetle_Stop(player, play);
    assert(!beetleActive && beetleState == BEETLE_STATE_IDLE && play->cameraPtrs[owned] == NULL);
    assert(Play_GetActiveCamId(play) == CAM_ID_MAIN);
    // The native parallel camera uses eyeNext. Its next button edge still
    // belongs to gameplay, with both the rendered and cached pose restored.
    play->state.input[0].press.button = BTN_L | BTN_Z;
    assert(mainCam->eyeNext.z == -140 && "post-stow recenter uses the old Beetle aim");
    assert(mainCam->eye.z == -140 && mainCam->at.z == 20 && mainCam->mode == CAM_MODE_NORMAL);
    assert(play->nextCamera == CAM_ID_MAIN && play->view.eye.z == -140 && play->view.fovy == 62.0f);
    assert(player->focusActor == NULL && player->zTargetActiveTimer == 0 && mainCam->target == NULL);
    assert(!(player->stateFlags2 & PLAYER_STATE2_LOCK_ON_WITH_SWITCH));
    assert(handoffs == 1);
    Beetle_DestroySubCam(play);
    assert(play->state.input[0].press.button == (BTN_L | BTN_Z) && handoffs == 1);

    // Cancel the aim without launching. The gameplay slot is already active
    // but its pose and first-person mode still belong to the Beetle.
    Beetle_CaptureCameraView(play);
    mainCam->eye = mainCam->eyeNext = (Vec3f){ 1200, 80, 900 };
    mainCam->mode = TEST_AIM_MODE;
    beetleActive = beetleFirstPerson = 1;
    beetleState = BEETLE_STATE_AIMING;
    Beetle_Stop(player, play);
    assert(mainCam->eyeNext.z == -140 && mainCam->mode == CAM_MODE_NORMAL && handoffs == 2);
    assert(!beetleActive && !beetleFirstPerson && play->view.eye.z == -140);
    puts("PASS native camera pose and renderer restored before post-stow recenter");
}
"""

def stow_boundaries(host, source):
    audio = "void AudioSfx_StopById(u32 id) {}" if host == "mm" else "void Audio_StopSfxById(u32 id) {}"
    aim = "CAM_MODE_FIRSTPERSON" if host == "mm" else "CAM_MODE_FIRST_PERSON"
    stop = audio + "\nvoid ItemEquip_PlayUnequipSFXForAction(PlayState* play, Player* p, s32 action) {}\n"
    if host == "soh":
        stop += block(read("soh/mods/items/helpers/camera_helper.c"), "void FirstPerson_Exit(") + "\n"
    stop += block(source, "static void Beetle_Stop(")
    return stop + f"\n#define TEST_AIM_MODE {aim}\n" + handoff_fixture

src=read('mm/mods/items/logic/item_beetle.c');play=read('mm/src/code/z_play.c')
# Baseline intentionally fails before the owned-camera fixture when no scoped
# ownership implementation is present; the old path gets a separate reproduction.
baseline = 'static u8 Beetle_OwnsSubCam(' not in src
head='''#include "global.h"
#include "mods/nei_oot_compat.h"
#include "mods/items/logic/item_beetle.h"
#include "mods/extended_player.h"
#include "mods/items/logic/item_dekuleaf.h"
#include "mods/items/logic/item_shovel.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
CustomItemState gCustomItemState;
'''
head+=beetle_state_declarations(src)
head+='''static int statusCalls, destroyed; static s16 uid=10;
void Camera_Init(Camera* camera, View* view, CollisionContext* col, PlayState* play) {
    memset(camera,0,sizeof(*camera)); camera->uid=uid++; camera->play=play;
}
s32 Camera_ChangeStatus(Camera* camera,s16 status) { assert(camera); ++statusCalls; camera->status=status; return 1; }
s32 Collider_DestroyCylinder(PlayState* play,ColliderCylinder* collider) { ++destroyed; return 1; }
'''
for marker in ['s16 Play_CreateSubCamera(', 's16 Play_GetActiveCamId(', 's32 Play_ChangeCameraStatus(', 'void Play_ClearCamera(', 'Camera* Play_GetCamera(']:head+=block(play,marker)+'\n'
if baseline:
    head+='s32 Camera_ChangeMode(Camera* camera,s16 mode) { camera->mode=mode; return 1; }\n'
    for marker in ['static void Beetle_DestroySubCam(', 'static void Beetle_CreateSubCam(']:head+=block(src,marker)+'\n'
    head+='''int main(void) {
        static PlayState play; static Camera mainCam;
        play.cameraPtrs[CAM_ID_MAIN]=&mainCam; play.activeCamId=CAM_ID_MAIN;
        s16 native=Play_CreateSubCamera(&play);Play_ChangeCameraStatus(&play,native,CAM_STATUS_ACTIVE);
        beetleSubCamId=SUBCAM_FREE;Beetle_CreateSubCam(&play);Beetle_DestroySubCam(&play);
        assert(play.activeCamId==native && "Beetle did not restore existing native camera");
        return 0;
    }\n'''
else:
    head += block(src, 'static u8 Beetle_OwnsSubCam(') + '\n'
    head += handoff_support('mm', src, play)
    for marker in ['static void Beetle_EndPiloting(', 'static void Beetle_DestroySubCam(', 'static u8 Beetle_CreateSubCam(', 'void Beetle_ResetTransient(']:
        head += block(src, marker) + '\n'
    head += stow_boundaries('mm', src)
if not baseline:
    head+='s32 Player_UpperAction_DekuLeaf(Player* p, PlayState* play) { return 0; }\n'
    head+='s32 Player_UpperAction_Shovel(Player* p, PlayState* play) { return 0; }\n'
    head+='#undef beetleActive\n#undef beetleState\n#undef beetleSubCamId\n'
    head+=block(read('mm/mods/items/custom_items_common.c'),'s32 CustomItems_BlocksMovement(')+'\n'
    head+='#define beetleActive gCustomItemState.beetleActive\n#define beetleState gCustomItemState.beetleState\n#define beetleSubCamId gCustomItemState.beetleSubCamId\n'
fixture='''
static PlayState play; static Player player; static Camera mainCamera;
static void Setup(void) {
    memset(&play,0,sizeof(play)); memset(&player,0,sizeof(player)); memset(&mainCamera,0,sizeof(mainCamera));
    memset(&gCustomItemState,0,sizeof(gCustomItemState));
    mainCamera.uid=uid++; mainCamera.status=CAM_STATUS_ACTIVE;
    mainCamera.setting=CAM_SET_DUNGEON0; mainCamera.mode=CAM_MODE_NORMAL;
    mainCamera.target=&player.actor;
    play.cameraPtrs[CAM_ID_MAIN]=&mainCamera; play.activeCamId=CAM_ID_MAIN;
    beetleSubCamId=SUBCAM_FREE; sBeetleOwner=NULL; sBeetlePlayer=NULL; sBeetleColInitialized=0;
    Beetle_ResetTransient(&player,&play); statusCalls=0;
}
int main(void) {
    Setup(); assert(!CustomItems_BlocksMovement(&player));
    beetleActive=1;beetleState=BEETLE_STATE_FLYING;beetleSubCamId=1;
    assert(CustomItems_BlocksMovement(&player));
    beetleSubCamId=SUBCAM_FREE; assert(!CustomItems_BlocksMovement(&player));
    beetleSubCamId=1;beetleState=BEETLE_STATE_RETURNING;assert(!CustomItems_BlocksMovement(&player));
    assert(!CustomItems_BlocksMovement(NULL));
    beetleActive=0; dlActive=1;dlBlowing=1;dlAnimTimer=1;
    player.heldItemAction=PLAYER_IA_DEKU_LEAF;player.upperActionFunc=Player_UpperAction_DekuLeaf;
    assert(CustomItems_BlocksMovement(&player));dlActive=0;
    shActive=1;shAnimating=1;shAnimTimer=1;
    player.heldItemAction=PLAYER_IA_SHOVEL;player.upperActionFunc=Player_UpperAction_Shovel;
    assert(CustomItems_BlocksMovement(&player));
    {
        Setup(); player.transformation=PLAYER_FORM_HUMAN;
        Camera saved=mainCamera;
        assert(Beetle_CreateSubCam(&play)); s16 owned=beetleSubCamId;
        assert(owned>=CAM_ID_SUB_FIRST && play.activeCamId==owned);
        Beetle_DestroySubCam(&play);
        assert(play.activeCamId==CAM_ID_MAIN && play.cameraPtrs[owned]==NULL);
        assert(mainCamera.setting==saved.setting && mainCamera.mode==saved.mode && mainCamera.target==saved.target);
        assert(mainCamera.status==CAM_STATUS_ACTIVE);
        // Existing native subcamera context is restored instead of forcing main.
        Setup(); s16 prior=Play_CreateSubCamera(&play); Camera* priorCam=play.cameraPtrs[prior];
        priorCam->setting=CAM_SET_DUNGEON0;priorCam->mode=CAM_MODE_TALK;priorCam->target=&player.actor;
        Play_ChangeCameraStatus(&play,prior,CAM_STATUS_ACTIVE); Camera priorSaved=*priorCam;
        assert(Beetle_CreateSubCam(&play));owned=beetleSubCamId;
        Beetle_DestroySubCam(&play);
        assert(play.activeCamId==prior && play.cameraPtrs[owned]==NULL);
        assert(priorCam->setting==priorSaved.setting && priorCam->mode==priorSaved.mode && priorCam->target==priorSaved.target);
        // Exhausted slots cannot pass CAM_ID_NONE to native aliasing APIs.
        Setup();while(Play_CreateSubCamera(&play)!=CAM_ID_NONE){}statusCalls=0;
        assert(!Beetle_CreateSubCam(&play));assert(statusCalls==0 && play.activeCamId==CAM_ID_MAIN);
        // Higher priority native cutscene wins, even when Beetle is cancelled.
        Setup();assert(Beetle_CreateSubCam(&play));owned=beetleSubCamId;
        s16 cut=Play_CreateSubCamera(&play);Play_ChangeCameraStatus(&play,cut,CAM_STATUS_ACTIVE);
        Beetle_DestroySubCam(&play);assert(play.activeCamId==cut && play.cameraPtrs[cut]!=NULL && play.cameraPtrs[owned]==NULL);
        // Recycled camera slot/address belongs to its new UID, never this tool.
        Setup();assert(Beetle_CreateSubCam(&play));owned=beetleSubCamId;
        Play_ClearCamera(&play,owned);s16 reused=Play_CreateSubCamera(&play);assert(reused==owned);
        Play_ChangeCameraStatus(&play,reused,CAM_STATUS_ACTIVE);statusCalls=0;
        Beetle_DestroySubCam(&play);assert(statusCalls==0 && play.activeCamId==reused && play.cameraPtrs[reused]!=NULL);
        // A changed previous camera UID falls back to main, without touching replacement.
        Setup();prior=Play_CreateSubCamera(&play);Play_ChangeCameraStatus(&play,prior,CAM_STATUS_ACTIVE);
        assert(Beetle_CreateSubCam(&play));owned=beetleSubCamId;
        Play_ClearCamera(&play,prior);assert(Play_CreateSubCamera(&play)==prior);
        Beetle_DestroySubCam(&play);assert(play.activeCamId==CAM_ID_MAIN && play.cameraPtrs[prior]!=NULL);
        // Destruction/re-entry tears down owned transient state; new Play ignored old handles.
        Setup();assert(Beetle_CreateSubCam(&play));owned=beetleSubCamId;
        beetleActive=1;beetleFirstPerson=1;player.unk_AA5=PLAYER_UNKAA5_3;
        player.stateFlags1|=PLAYER_STATE1_8;sBeetleColInitialized=1;
#ifdef TEST_BEETLE_DRAW_PENDING
        sBeetleDrawPending=45;
#endif
        Beetle_ResetTransient(&player,&play);
#ifdef TEST_BEETLE_DRAW_PENDING
        assert(sBeetleDrawPending==0);
#endif
        assert(!beetleActive && !beetleFirstPerson && !sBeetleColInitialized && player.unk_AA5==PLAYER_UNKAA5_0);
        assert(!(player.stateFlags1&PLAYER_STATE1_8) && play.cameraPtrs[owned]==NULL);
        Setup();assert(Beetle_CreateSubCam(&play));owned=beetleSubCamId;
        static Player replacement; replacement.stateFlags1=PLAYER_STATE1_8;
        Beetle_ResetTransient(&replacement,&play);assert(play.cameraPtrs[owned]==NULL);
        assert(replacement.stateFlags1==PLAYER_STATE1_8);
        Setup();assert(Beetle_CreateSubCam(&play));static PlayState other;static Player otherPlayer;
        statusCalls=0;Beetle_ResetTransient(&otherPlayer,&other);assert(statusCalls==0 && !beetleActive && beetleSubCamId==SUBCAM_FREE);
    }
    Setup(); handoffs = 0; CheckPostStowView(&play, &player, &mainCamera);
    puts("PASS native MM camera return context, exhausted slots, cutscene priority, recycled UIDs, transient cleanup for the human player");
}
'''
if not baseline: head+=fixture
with tempfile.TemporaryDirectory(prefix='mm-beetle-camera-') as t:
    work=Path(t);source=work/'test.c';source.write_text(head);obj=work/'test'
    includes=['.','mm','mm/2s2h','mm/include','mm/include/PR','mm/src','mm/assets','libultraship/include','combo']
    cmd=[os.environ.get('CC','cc'),'-std=gnu17','-w','-Wno-error=incompatible-pointer-types','-Wno-error=int-conversion','-DCOMBO_BUILD','-DF3DEX_GBI_2','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-no-pie',*[ '-I'+str(ROOT/x) for x in includes],str(source),'-lm','-o',str(obj)]
    subprocess.run(cmd,check=True);subprocess.run([str(obj)],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
# Compile OoT's same stow path with its native camera lookup, status and vector setters.
oot = read("soh/mods/items/logic/item_beetle.c")
if not baseline and "static u8 Beetle_OwnsSubCam(" in oot:
    native_play = read("soh/src/code/z_play.c")
    oot_test = """
#include "global.h"
#include "mods/items/logic/item_beetle.h"
#include "mods/extended_player.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
CustomItemState gCustomItemState;
#undef osSyncPrintf
#define osSyncPrintf(...) ((void)0)
static s16 uid = 10;
void Camera_Init(Camera* camera, View* view, CollisionContext* col, PlayState* play) {
    memset(camera, 0, sizeof(*camera));
    camera->uid = uid++;
    camera->play = play;
}
s16 Camera_ChangeStatus(Camera* camera, s16 status) {
    assert(camera);
    camera->status = status;
    return status;
}
"""
    oot_test += beetle_state_declarations(oot)
    for marker in ("s16 Play_CreateSubCamera(", "s16 Play_GetActiveCamId(", "s16 Play_ChangeCameraStatus(",
                   "void Play_ClearCamera(", "Camera* Play_GetCamera("):
        oot_test += block(native_play, marker) + "\n"
    oot_test += block(oot, "static u8 Beetle_OwnsSubCam(") + "\n"
    oot_test += handoff_support("soh", oot, native_play)
    for marker in ("static void Beetle_DestroySubCam(", "static u8 Beetle_CreateSubCam("):
        oot_test += block(oot, marker) + "\n"
    oot_test += stow_boundaries("soh", oot)
    oot_test += """
int main(void) {
    static PlayState play;
    static Player player;
    static Camera mainCamera;
    mainCamera.uid = uid++;
    mainCamera.status = CAM_STAT_ACTIVE;
    mainCamera.mode = CAM_MODE_NORMAL;
    mainCamera.setting = CAM_SET_DUNGEON0;
    mainCamera.player = &player;
    play.cameraPtrs[CAM_ID_MAIN] = &mainCamera;
    sBeetleOwner = &play;
    sBeetlePlayer = &player;
    beetleSubCamId = SUBCAM_FREE;
    CheckPostStowView(&play, &player, &mainCamera);
}
"""
    with tempfile.TemporaryDirectory(prefix="oot-beetle-camera-") as folder:
        source = Path(folder) / "test.c"
        binary = Path(folder) / "test"
        source.write_text(oot_test)
        includes = (ROOT, ROOT / "soh", ROOT / "soh/include", ROOT / "soh/include/PR",
                    ROOT / "soh/src", ROOT / "soh/assets", ROOT / "libultraship/include")
        subprocess.run([os.environ.get("CC", "cc"), "-std=gnu17", "-w", "-DF3DEX_GBI_2",
                        "-DLOG_LEVEL_GAME_PRINTS=0", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                        "-no-pie", *["-I" + str(path) for path in includes], str(source), "-lm", "-o", str(binary)],
                       check=True)
        subprocess.run([str(binary)], check=True, env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})

# Compile both production rotation helpers and compare actual formula results
# under equivalent invert/mirrored options, not a mirrored implementation.
mm_rotation=block(read('mm/mods/items/helpers/camera_helper.c'),'void Projectile_UpdateRotationFromStick(')
oot_rotation=block((ROOT/'soh/mods/items/helpers/camera_helper.c').read_text(),'void Projectile_UpdateRotationFromStick(').replace('Projectile_UpdateRotationFromStick','Oot_Rotation')
rotation=r'''
#include <assert.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
typedef int16_t s16; typedef int8_t s8; typedef float f32;
typedef struct { struct { s8 stick_x,stick_y; } rel; } Input;
typedef struct { struct { Input input[1]; } state; } PlayState;
#define SQ(x) ((x)*(x))
#define GI_INVERT_FIRST_PERSON_AIM_X 0
#define GI_INVERT_FIRST_PERSON_AIM_Y 1
#define CVAR_SETTING(x) x
#define CVAR_ENHANCEMENT(x) x
static int invertX,invertY,mirror;
static int GameInteractor_InvertControl(int axis) { return axis==0 ? ((invertX^mirror)?-1:1) : (invertY?-1:1); }
static int CVarGetInteger(const char* key,int defaultValue) {
 if(!strcmp(key,"Controls.InvertAimingXAxis"))return invertX;
 if(!strcmp(key,"Controls.InvertAimingYAxis"))return invertY;
 if(!strcmp(key,"MirroredWorld"))return mirror;
 return defaultValue;
}
'''+mm_rotation+'\n'+oot_rotation+r'''
int main(void) {
 PlayState play={0};
 for(invertX=0;invertX<2;++invertX) for(invertY=0;invertY<2;++invertY) for(mirror=0;mirror<2;++mirror)
 for(int x=-60;x<=60;x+=60) for(int y=-60;y<=60;y+=60) {
  play.state.input[0].rel.stick_x=x;play.state.input[0].rel.stick_y=y;
  s16 mmYaw=100,mmPitch=0,ootYaw=100,ootPitch=0;
  Projectile_UpdateRotationFromStick(&mmYaw,&mmPitch,&play,0x360,0x3000);
  Oot_Rotation(&ootYaw,&ootPitch,&play,0x360,0x3000);
  assert(mmYaw==ootYaw && mmPitch==ootPitch);
 }
 puts("PASS production OoT/MM Beetle steering parity across both invert axes and mirrored world");
}
'''
with tempfile.TemporaryDirectory(prefix='beetle-steering-parity-') as t:
 source=Path(t)/'test.c';source.write_text(rotation);binary=Path(t)/'test'
 subprocess.run([os.environ.get('CC','cc'),'-std=gnu17','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(source),'-lm','-o',str(binary)],check=True)
 subprocess.run([str(binary)],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
# The existing native player movement bridge must hold only piloted flight.
movement=block(read('mm/mods/items/custom_items_common.c'),'s32 CustomItems_BlocksMovement(')
assert 'beetleActive' in movement and 'beetleSubCamId != SUBCAM_FREE' in movement
flight=block(src,'static void Beetle_StateFlying(')
assert 'p->stateFlags1 |= PLAYER_STATE1_BOOMERANG_THROWN' not in flight
reset=block(read('mm/mods/items/custom_items_stow.c'),'void CustomItems_ResetTransientTools(')
assert 'Beetle_ResetTransient(p, play);' in reset
print('PASS native movement/lifecycle integration seams; no phantom Zora boomerang camera mode')
