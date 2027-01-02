#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "combo/gameplay/hydromancer/HydromancerActions.h"
#include "native_flags.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t s32;
typedef int EquipSlot;
typedef int DpadEquipSlot;
enum {
    BTN_A=1, BTN_B=2, BTN_R=4, BTN_L=8, BTN_CLEFT=16, BTN_CDOWN=32, BTN_CRIGHT=64,
    BTN_DUP=128, BTN_DDOWN=256, BTN_DLEFT=512, BTN_DRIGHT=1024,
    AC_HIT=2, AC_ON=1, CAM_ID_MAIN=0, CAM_MODE_FIRST_PERSON=1, CAM_MODE_FIRSTPERSON=1,
    TRANS_TRIGGER_OFF=0, TRANS_MODE_OFF=0, MSGMODE_NONE=0,
    PLAYER_IA_FISHING_POLE=4, PLAYER_IA_FISHING_ROD=4,
    PLAYER_UNKAA5_0=0, PLAYER_UNKAA5_1=1, PLAYER_UNKAA5_2=2, PLAYER_UNKAA5_3=3,
    PLAYER_UNKAA5_4=4, PLAYER_UNKAA5_5=5,
    MINIGAME_STATUS_INACTIVE=0, MINIGAME_STATUS_END=2,
    ACTORCTX_FLAG_PICTO_BOX_ON=1, ACTOR_FLAG_OCARINA_INTERACTION=1,
    NA_SE_EV_OUT_OF_WATER=1, ITEM_MEDALLION_WATER=1, ITEM_NONE=0
};
#ifndef PLAYER_STATE3_PAUSE_ACTION_FUNC
#define PLAYER_STATE3_PAUSE_ACTION_FUNC PLAYER_STATE3_4
#endif
typedef struct { u32 button; } Pad;
typedef struct { Pad cur, press, rel; } Input;
typedef struct { int mode; } Camera;
typedef struct Player {
    u32 stateFlags1, stateFlags3;
    int heldItemAction, unk_AA5, human, active, movementBlocked;
    struct { u32 flags; } actor;
    struct { struct { u32 acFlags; } base; } cylinder;
} Player;
typedef struct {
    Player* player;
    int transitionTrigger, transitionMode, cutscene, shootingGalleryStatus, bombchuBowlingStatus,
        beetleCamera, bButtonAmmoPlusOne, prompt;
    Camera camera;
    struct { int state; } pauseCtx;
    struct { int msgMode; } msgCtx;
    struct { int isOverrideInputOn; u32 flags; } actorCtx;
    struct { struct { int num; } curRoom; } roomCtx;
    struct { u32 frames; Input input[1]; } state;
} PlayState;
static struct {
    int health, minigameStatus;
    struct { struct { struct { int health; } playerData; } saveInfo; } save;
} gSaveContext;
enum { HYDRO_POOL=8 };
static struct {
    PlayState* play; Player* owner;
    HydroActions actions;
    struct { int unused; } shots[HYDRO_POOL];
    struct { struct { u32 acFlags; } base; } guard;
    int torrentLoop, barrierLoop, impactCooldown, filtered, visualBarrier, waveVisual, firstPerson, room;
    u32 savedCur, savedPress, savedRel, filteredMask, lastFrame;
    s32 health;
} sHydro;
static unsigned spawned;
#define GET_PLAYER(play) ((play)->player)
#define HydroHuman(p) ((p)->human)
#define Hydromancer_IsActive(p) ((p)->active)
#define Play_InCsMode(play) ((play)->cutscene)
#define Play_GetCamera(play,id) (&(play)->camera)
#define Beetle_HasFlightCamera(play) ((play)->beetleCamera)
#define CustomItems_BlocksMovement(p) ((p)->movementBlocked)
#define MagicMirror_PromptOwnsPlayer(play,p) ((play)->prompt)
#define CVarGetInteger(key,def) (def)
#define Player_GetItemOnButton(play,p,i) ITEM_NONE
#define Player_Dpad_GetItemOnButton(play,p,i) ITEM_NONE
#define Player_PlaySfx(p,id) ((void)0)
static void HydroReset(Player* p) { p->active=0; sHydro.owner=NULL; }
#define MedallionLoop_Stop(loop) (*(loop)=0)
static void HydroSustainAudio(PlayState* play, Player* p, int allowed, int b, int previousBarrier) {
    (void)play; (void)p; (void)allowed; (void)b; (void)previousBarrier;
}
static void HydroRegisterGuard(PlayState* play, Player* p) { (void)play; (void)p; }
static void HydroSpawn(PlayState* play, Player* p, u8 kind) { (void)play; (void)p; spawned|=kind; }
static void HydroTickShots(PlayState* play, Player* p, int allowed) { (void)play; (void)p; (void)allowed; }
#ifdef HYDRO_HOST_MM
static const u16 sPlayerItemButtons[]={BTN_B,BTN_CLEFT,BTN_CDOWN,BTN_CRIGHT};
static const u16 sDpadItemButtons[]={BTN_DUP,BTN_DDOWN,BTN_DLEFT,BTN_DRIGHT};
#else
/* OoT has a different native Player_GetItemOnButton signature. */
#undef Player_GetItemOnButton
#define Player_GetItemOnButton(play,i) ITEM_NONE
#endif
#include "native_input.inc"
static Player p;
static PlayState play;
static void health(int value) {
    gSaveContext.health = gSaveContext.save.saveInfo.playerData.health = value;
}
static void reset(void) {
    memset(&sHydro,0,sizeof(sHydro)); memset(&p,0,sizeof(p)); memset(&play,0,sizeof(play));
    memset(&gSaveContext,0,sizeof(gSaveContext));
    p.human=p.active=1; play.player=&p;
    sHydro.play=&play; sHydro.owner=&p;
    health(100); sHydro.health=100;
    play.state.frames=sHydro.lastFrame=1;
}
static void setPad(u32 cur,u32 press,u32 rel) {
    play.state.input[0]=(Input){{cur},{press},{rel}};
    ++play.state.frames;
    spawned=0;
}
static void step(u32 cur,u32 press,u32 rel,int filtered) {
    setPad(cur,press,rel);
    HydroBeginInput(&play,&p);
    assert(!!sHydro.filtered==filtered);
    if (filtered) {
        const u32 mask = BTN_B|BTN_R;
        assert(play.state.input[0].cur.button==(cur&~mask));
        assert(play.state.input[0].press.button==(press&~mask));
        assert(play.state.input[0].rel.button==(rel&~mask));
    }
    HydroEndInput(&play,&p);
    assert(play.state.input[0].cur.button==cur);
    assert(play.state.input[0].press.button==press);
    assert(play.state.input[0].rel.button==rel);
}
#define blocked(expr) do { reset(); expr; assert(!HydroControls(&play,&p)); \
    step(BTN_B|BTN_R,BTN_B|BTN_R,0,0); assert(!spawned); } while (0)
int main(void) {
    reset(); assert(HydroControls(&play,&p));
    blocked(play.pauseCtx.state=1);
    blocked(play.msgCtx.msgMode=1);
    blocked(play.cutscene=1);
    blocked(p.stateFlags3=PLAYER_STATE3_PAUSE_ACTION_FUNC);
#ifdef COMBO_BUILD
    blocked(play.prompt=1);
#endif
#ifdef HYDRO_HOST_MM
    blocked(gSaveContext.minigameStatus=1);
    blocked(play.actorCtx.isOverrideInputOn=1);
    blocked(play.bButtonAmmoPlusOne=1);
    blocked(p.heldItemAction=PLAYER_IA_FISHING_ROD);
    blocked(p.movementBlocked=1);
    blocked(play.actorCtx.flags=ACTORCTX_FLAG_PICTO_BOX_ON);
    blocked(p.actor.flags=ACTOR_FLAG_OCARINA_INTERACTION);
    blocked(p.unk_AA5=PLAYER_UNKAA5_3);
    blocked(p.unk_AA5=PLAYER_UNKAA5_5);
    blocked(p.stateFlags1=PLAYER_STATE1_100000);
    blocked(p.unk_AA5=PLAYER_UNKAA5_2; play.camera.mode=CAM_MODE_FIRSTPERSON);
    reset(); gSaveContext.minigameStatus=MINIGAME_STATUS_END;
    assert(HydroControls(&play,&p));
#else
    blocked(play.shootingGalleryStatus=1);
    blocked(play.bombchuBowlingStatus=1);
    blocked(p.heldItemAction=PLAYER_IA_FISHING_POLE);
    blocked(play.beetleCamera=1);
#endif
    reset();
#ifdef HYDRO_HOST_MM
    p.unk_AA5=PLAYER_UNKAA5_1;
    p.stateFlags1=PLAYER_STATE1_100000;
    play.camera.mode=CAM_MODE_FIRSTPERSON;
#else
    p.stateFlags1=PLAYER_STATE1_FIRST_PERSON;
    play.camera.mode=CAM_MODE_FIRST_PERSON;
#endif
    assert(HydroFirstPerson(&play) && HydroControls(&play,&p));
    step(BTN_B|BTN_R,BTN_B|BTN_R,0,1); assert(!spawned);
    step(BTN_R,0,BTN_B,1); assert(spawned==HYDRO_BOLT);
    reset();
    step(BTN_B,BTN_B,0,1);
    step(BTN_L|BTN_B|BTN_R,BTN_L|BTN_R,0,0); assert(!spawned);
    step(0,0,BTN_L|BTN_B|BTN_R,1); assert(!spawned);
    reset();
    step(BTN_B,BTN_B,0,1);
    play.state.frames+=2;
    step(0,0,BTN_B,1); assert(!spawned);
    step(BTN_B,BTN_B,0,1); step(0,0,BTN_B,1); assert(spawned==HYDRO_BOLT);
    reset();
    step(BTN_B,BTN_B,0,1);
    for (int i=1; i<HYDRO_HOLD_TICKS; ++i) step(BTN_B,0,0,1);
    assert(spawned==HYDRO_TORRENT);
    play.state.frames+=2;
    for (int i=0; i<20; ++i) { step(BTN_B,0,0,1); assert(!spawned); }
    step(0,0,BTN_B,1); assert(!spawned);
    step(BTN_B,BTN_B,0,1); step(0,0,BTN_B,1); assert(spawned==HYDRO_BOLT);
    reset();
    step(BTN_B,BTN_B,0,1);
    health(95);
    step(0,0,BTN_B,1); assert(!spawned);
    reset();
    step(BTN_B,BTN_B,0,1);
    p.cylinder.base.acFlags=AC_HIT;
    step(0,0,BTN_B,1); assert(!spawned);
    reset();
    step(BTN_B,BTN_B,0,1);
    step(0,0,0,1); assert(!spawned); /* release swallowed outside the action */
    reset();
    step(BTN_R,BTN_R,0,1); assert(spawned==HYDRO_BARRIER);
    play.state.frames+=2;
    step(BTN_R,0,0,1); assert(!spawned && !sHydro.visualBarrier);
    step(BTN_R,0,0,1); assert(!spawned && !sHydro.visualBarrier);
    step(0,0,BTN_R,1);
    step(BTN_R,BTN_R,0,1); assert(spawned==HYDRO_BARRIER && sHydro.visualBarrier);
    reset();
    step(BTN_R,BTN_R,0,1); assert(spawned==HYDRO_BARRIER);
    play.msgCtx.msgMode=1;
    step(BTN_R,0,0,0); assert(!spawned && !sHydro.visualBarrier);
    step(0,0,BTN_R,0);
    play.msgCtx.msgMode=0;
    step(BTN_R,BTN_R,0,1); assert(spawned==HYDRO_BARRIER && sHydro.visualBarrier);
    reset();
    step(BTN_B,BTN_B,0,1);
    ++play.roomCtx.curRoom.num;
    step(0,0,BTN_B,1); assert(!spawned);
}
