// Compile the exact shared player implementation against mock native APIs.
// This is a state-machine fixture, not a replacement for native host compilation.
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
#include "combo/gameplay/MedallionAppearance.h"
using s32 = int32_t;
using u32 = uint32_t;
using u8 = uint8_t;
using ItemId = s32;
enum { ITEM_MEDALLION_WATER=1, ITEM_MEDALLION_LIGHT, ITEM_MEDALLION_SPIRIT, ITEM_MEDALLION_FOREST,
       ITEM_MEDALLION_SHADOW, ITEM_MEDALLION_FIRE, ITEM_MASK_GERUDO, ITEM_OOT_MASK_PLACEHOLDER };
enum { BTN_A=1, BTN_B=2, BTN_CUP=4, BTN_L=8, BTN_CLEFT=16 };
enum { GAMEMODE_NORMAL=0, MSGMODE_NONE=0, TEXT_STATE_CHOICE=1, TRANS_TRIGGER_OFF=0, TRANS_MODE_OFF=0 };
enum { BGCHECKFLAG_GROUND=1, PLAYER_STATE1_20000000=0x20000000, PLAYER_STATE1_IN_CUTSCENE=0x100,
       PLAYER_STATE1_DEAD=0x800, MM_PLAYER_FORM_GERUDO=3, CUSTOM_FORM_NONE=0, CUSTOM_FORM_GERUDO=7 };
struct Pad { unsigned button; int stick_x,stick_y; };
struct Input { Pad cur, press, rel; };
struct Player {
    u32 stateFlags1{};
    float speedXZ{},linearVelocity{};
    int yaw{};
    struct { float speed{},speedXZ{}; int bgCheckFlags{BGCHECKFLAG_GROUND};
        struct { float x{},z{}; } velocity;
        struct { struct { int y{}; } rot; } shape;
    } actor;
};
struct PlayState {
    struct { int currentTextId{},textId{},msgMode{},msgLength{},choiceIndex{}; } msgCtx;
    struct { int state{}; } pauseCtx;
    struct { int status{}; struct { int num{}; } curRoom; struct { int num{-1}; } prevRoom; } roomCtx;
    struct { Input input[1]{}; } state;
    int transitionTrigger{},transitionMode{},sceneNum{};
    Player* player{};
};
struct { int fileNum{},gameMode{}; } gSaveContext;
struct { u8 medallionAppearance{}; } saved;
auto Nei_Save(){return &saved;}
PlayState* gPlayState{};
#define GET_PLAYER(play) ((play)->player)
static int active{}, nativeCalls{}, errors{}, mode{1}, cursor{6};
static unsigned owned=127;
static bool enabled=true, controls=true, maskEnable=true, gerudoActive=false, magic=true;
static u8 sMedallionExplicitItemUse;
static int CVarGetInteger(const char*,int){return maskEnable;}
static void CVarSetInteger(const char*,int v){mode=v;}
static int HydroEnabled(){return enabled;}
static int HydroFirstPerson(PlayState*){return 0;}
static int HydroControls(PlayState* p,Player* player){return controls && !p->msgCtx.msgMode && !player->stateFlags1;}
static int Player_BanjoHasGameplayInput(PlayState*,Player*){return controls;}
static void LuminaryError(){++errors;}
#define FORM(name,idx) static int name##Owned(){return (owned & (1u<<(idx-1)))!=0;} \
    static int name##Active(Player*){return active==idx;} \
    static void name##Reset(Player*){if(active==idx)active=0;}
FORM(Hydro,1)
FORM(Luminary,2)
FORM(Soulweaver,3)
FORM(Zephyr,4)
FORM(Nightstalker,5)
FORM(Pyreborn,6)
static u8 Hydromancer_IsActive(Player* p){return HydroActive(p);}
#ifdef HYDRO_HOST_MM
static int OotMask_CursorIndex(){return cursor;}
static int OotMask_IsOwnedIndex(int idx){return idx==6 && (owned & 64);}
static int CustomForms_ActiveForm(){return gerudoActive ? CUSTOM_FORM_GERUDO : CUSTOM_FORM_NONE;}
#else
static int CustomForms_GerudoOwned(){return (owned & 64)!=0;}
static int TransformMasks_IsTransformedAny(){return gerudoActive && mode;}
static int MmForm_GetCurrentForm(){return MM_PLAYER_FORM_GERUDO;}
static const char* CustomForms_ActiveSkin(){return gerudoActive && !mode ? "gerudo" : nullptr;}
#endif
static int MedallionCosmeticAppearance(PlayState*,Player*){return active ? 0 : saved.medallionAppearance;}
static void Message_StartTextbox(PlayState* p,int id,void*){
    p->msgCtx.textId=p->msgCtx.currentTextId=id;p->msgCtx.msgMode=1;p->msgCtx.msgLength=30;
}
static void Message_CloseTextbox(PlayState* p){p->msgCtx.msgMode=0;p->msgCtx.msgLength=0;}
static int Message_GetState(decltype(PlayState::msgCtx)* m){return m->msgMode ? TEXT_STATE_CHOICE : 0;}
static bool Message_ShouldAdvance(PlayState* p){return (p->state.input[0].press.button&BTN_A)!=0;}
static void Player_UseItem(PlayState*,Player*,s32 item){
    assert(sMedallionExplicitItemUse);++nativeCalls;
    if(item>=1&&item<=6){if(magic)active=item;}
    else gerudoActive=!gerudoActive;
}
#include "combo/gameplay/medallion/FormChoicePlayer.inc"

static PlayState scene;
static Player player;
static void reset(){
    scene=PlayState{};player=Player{};scene.player=&player;gPlayState=&scene;gSaveContext={};
    FormChoice_Release(&scene,&player,0);saved={};mode=1;cursor=6;owned=127;enabled=controls=maskEnable=magic=true;
    active=nativeCalls=errors=0;gerudoActive=false;
}
static void choose(int idx, unsigned button=BTN_A){
    scene.msgCtx.choiceIndex=idx; scene.state.input[0].press.button=button|BTN_CLEFT;
    FormChoice_BeginTick(&scene,&player);
    assert(!scene.msgCtx.msgMode && !nativeCalls);
    FormChoice_BeginTick(&scene,&player);
    Input copy{};copy.press.button=BTN_B;FormChoice_FilterPad(&scene,&player,&copy);
    assert(!copy.press.button);FormChoice_EndTick(&scene,&player);
    assert(!FormChoice_CurrentKind() && !player.stateFlags1);
}
int main(){
    for(int k=1;k<=6;++k){
        reset();assert(FormChoice_Request(&scene,&player,k));assert(FormChoice_CurrentKind()==k);
        assert(!active && !nativeCalls && !saved.medallionAppearance);choose(0);assert(active==k&&nativeCalls==1);
        assert(!FormChoice_Request(&scene,&player,k)); // Existing native exit.
        reset();assert(FormChoice_Request(&scene,&player,k));choose(1);
        assert(saved.medallionAppearance==k && !active && !nativeCalls);
        assert(MedallionAppearance_UsesWaterWalking(saved.medallionAppearance)==(k==1));
        assert(FormChoice_Request(&scene,&player,k) && !saved.medallionAppearance);
        reset();assert(FormChoice_Request(&scene,&player,k));choose(0,BTN_B);assert(!nativeCalls&&!active);
        reset();owned=0;assert(FormChoice_Request(&scene,&player,k));assert(!FormChoice_CurrentKind()&&errors==1);
        reset();enabled=false;assert(!FormChoice_Request(&scene,&player,k));
        reset();scene.state.input[0].cur.button=BTN_L;assert(!FormChoice_Request(&scene,&player,k));
    }
#ifdef HYDRO_HOST_MM
    const int mask=ITEM_OOT_MASK_PLACEHOLDER;
#else
    const int mask=ITEM_MASK_GERUDO;
#endif
    reset();assert(FormChoice_Request(&scene,&player,mask));choose(1);assert(!mode&&gerudoActive&&nativeCalls==1);
    assert(!FormChoice_Request(&scene,&player,mask));
    reset();mode=0;assert(FormChoice_Request(&scene,&player,mask));choose(0);assert(mode&&gerudoActive);
    reset();assert(FormChoice_Request(&scene,&player,mask));choose(1,BTN_B);assert(mode&&!gerudoActive&&!nativeCalls);
    reset();assert(FormChoice_Request(&scene,&player,1));scene.sceneNum=1;FormChoice_BeginTick(&scene,&player);
    assert(!scene.msgCtx.msgMode&&!FormChoice_CurrentKind()&&!player.stateFlags1&&!nativeCalls);
    reset();assert(FormChoice_Request(&scene,&player,1));scene.roomCtx.curRoom.num=1;FormChoice_BeginTick(&scene,&player);
    assert(!FormChoice_CurrentKind()&&!nativeCalls);
    reset();assert(FormChoice_Request(&scene,&player,1));gSaveContext.fileNum=1;FormChoice_BeginTick(&scene,&player);
    assert(!FormChoice_CurrentKind()&&!nativeCalls);
    reset();assert(FormChoice_Request(&scene,&player,1));player.stateFlags1|=PLAYER_STATE1_DEAD;FormChoice_BeginTick(&scene,&player);
    assert(!FormChoice_CurrentKind()&&!nativeCalls&&player.stateFlags1==PLAYER_STATE1_DEAD);
    reset();assert(FormChoice_Request(&scene,&player,1));magic=false;choose(0);assert(!active&&nativeCalls==1);
    reset();assert(FormChoice_Request(&scene,&player,1));scene.msgCtx.textId=scene.msgCtx.currentTextId=42;
    FormChoice_BeginTick(&scene,&player);assert(!FormChoice_CurrentKind()&&scene.msgCtx.msgMode&&!nativeCalls);
    reset();assert(!FormChoice_Request(&scene,&player,99));
    std::puts("Shared transformation chooser fixture: PASS");
}
