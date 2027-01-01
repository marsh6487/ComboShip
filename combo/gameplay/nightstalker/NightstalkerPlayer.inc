/* Private normal-player implementation shared by the two native hosts.
 * R3 is an original pose export. Combat uses native, target-scoped AT/AC;
 * no scripted actor damage, enemy marks, spell actors, or progression writes. */
#include "combo/gameplay/nightstalker/NightstalkerActions.h"
#include "combo/gameplay/nightstalker/NightstalkerPoseFrames.h"
#define NIGHT_STRIKES 6
#define NIGHT_SCAN_LIMIT 64
#define NIGHT_DASH_SPEED 12.0f
#define NIGHT_DASH_RANGE (NIGHT_DASH_SPEED*(NIGHTSTALKER_DASH_END-NIGHTSTALKER_DASH_BEGIN))
#define NIGHT_AMBUSH_RANGE 160.0f
typedef struct {
    ColliderCylinder hit;
    Actor* intended;
    s16 id;
    u32 frame;
    u8 registered;
} NightstalkerStrike;
static struct {
    PlayState* play;
    Player* owner;
    NightstalkerActions actions;
    MedallionLoop veilSound;
    NightstalkerStrike strikes[NIGHT_STRIKES];
    Actor* ambushTarget;
    Vec3f blinkFrom,blinkTo,trail[10];
    s16 targetId,dashYaw;
    s32 room,health;
    u32 lastFrame,filteredMask,savedCur,savedPress,savedRel;
    u8 active,firstPerson,filtered,canAct,trailCount,ambushValid,previousCharge,veilHeld;
} sNightstalker;

static int NightstalkerOwned(void) {
#ifdef HYDRO_HOST_MM
    return (Nei_Save()->ootQuestItems&(1u<<OOT_QUEST_MEDALLION_SHADOW))!=0;
#else
    return CHECK_QUEST_ITEM(QUEST_MEDALLION_SHADOW)!=0;
#endif
}
static int NightstalkerActive(Player* p) {
    return sNightstalker.active&&sNightstalker.owner==p&&HydroEnabled()&&NightstalkerOwned()&&HydroHuman(p);
}
static int NightstalkerBodyReady(Player* p) {
    return NightstalkerActive(p)&&!sNightstalker.firstPerson&&
        (sNightstalker.actions.phase!=NIGHTSTALKER_ACTIVATE||
         sNightstalker.actions.ticks>=NIGHTSTALKER_ACTIVATE_TICKS/2);
}
static int NightstalkerMaterialPhase(Player* p) {
    if(!NightstalkerActive(p)||!sNightstalker.canAct)return 0;
    if(NightstalkerFullyHidden(&sNightstalker.actions))return 3;
    if(NightstalkerBlinking(&sNightstalker.actions))return 2;
    return NightstalkerVeilProtects(&sNightstalker.actions,sNightstalker.veilHeld)?1:0;
}
static int NightstalkerRoomReady(PlayState* play) {
    return play==sNightstalker.play&&play->roomCtx.curRoom.num>=0&&
        play->roomCtx.curRoom.num==sNightstalker.room&&!play->roomCtx.status&&play->roomCtx.prevRoom.num<0&&
        play->transitionTrigger==TRANS_TRIGGER_OFF&&play->transitionMode==TRANS_MODE_OFF;
}
static void NightstalkerStopStrikes(void) {
    for(int i=0;i<NIGHT_STRIKES;++i){
        sNightstalker.strikes[i].hit.base.atFlags&=~AT_ON;
        sNightstalker.strikes[i].registered=0;
        sNightstalker.strikes[i].intended=NULL;
    }
}
static void NightstalkerCancel(void) {
    MedallionLoop_Stop(&sNightstalker.veilSound);
    NightstalkerActions_Cancel(&sNightstalker.actions);
    NightstalkerStopStrikes();
    sNightstalker.ambushValid=sNightstalker.trailCount=sNightstalker.previousCharge=sNightstalker.veilHeld=0;
    sNightstalker.ambushTarget=NULL;
}
static void NightstalkerReset(Player* p) {
    if(sNightstalker.owner!=p)return;
    NightstalkerCancel();
    sNightstalker.active=sNightstalker.canAct=0;
    sNightstalker.owner=NULL;sNightstalker.play=NULL;
    /* Filter restoration still belongs to EndInput in this update. */
}
static int NightstalkerCanAct(PlayState* play,Player* p) {
    return HydroControls(play,p)&&Player_BanjoHasGameplayInput(play,p)&&NightstalkerNativeCanAct(play,p)&&
        !HydroFirstPerson(play)&&LuminaryGrounded(p)&&LuminarySafePoly(play,p->actor.floorPoly,p->actor.floorBgId);
}
static int NightstalkerUseItem(PlayState* play,Player* p,s32 item) {
    if(p!=GET_PLAYER(play)||!HydroEnabled()||(play->state.input[0].cur.button&BTN_L))return 0;
    if(item!=ITEM_MEDALLION_SHADOW){
        if (sMedallionExplicitItemUse && item != ITEM_NONE && NightstalkerActive(p))
            NightstalkerReset(p);
        return 0;
    }
    if(NightstalkerActive(p)){Player_PlaySfx(p,NA_SE_EN_PO_DISAPPEAR);NightstalkerReset(p);return 1;}
    if(!NightstalkerOwned()||!NightstalkerCanAct(play,p)||
       play->roomCtx.curRoom.num<0||play->roomCtx.status||play->roomCtx.prevRoom.num>=0||
       !ItemMagic_HasEnough(play,NIGHTSTALKER_ENTRY_COST)){
        LuminaryError();return 1;
    }
    PyrebornReset(p);
    HydroReset(p);LuminaryReset(p);SoulweaverReset(p);ZephyrReset(p);
    sNightstalker.play=play;sNightstalker.owner=p;sNightstalker.active=sNightstalker.canAct=1;
    sNightstalker.room=play->roomCtx.curRoom.num;
    sNightstalker.lastFrame=play->state.frames;sNightstalker.health=LuminaryHealth();
    sNightstalker.firstPerson=sNightstalker.trailCount=sNightstalker.ambushValid=
        sNightstalker.previousCharge=sNightstalker.veilHeld=0;
    sNightstalker.ambushTarget=NULL;
    NightstalkerStopStrikes();
    ItemMagic_Consume(play,NIGHTSTALKER_ENTRY_COST);
    NightstalkerActions_Enter(&sNightstalker.actions);
    Player_PlaySfx(p,NA_SE_EV_FANTOM_WARP_S2);
    Player_UseItem(play,p,ITEM_NONE);
    return 1;
}
/* Shared conservative live enemy gate (includes OoT enemy souls, MM's
 * native attention/soul gate, excludes friendly/interactive/heavy actors). */
static int NightstalkerEnemy(PlayState* play,Actor* a) {
    return ZephyrEnemy(play,a);
}
static Actor* NightstalkerLiveTarget(PlayState* play,Actor* expected,s16 id) {
    int scanned=0;
    for(Actor* a=ZephyrFirstEnemy(play);a&&scanned++<NIGHT_SCAN_LIMIT;a=a->next){
        if(a==expected&&a->id==id&&NightstalkerEnemy(play,a))return a;
    }
    return NULL;
}
static int NightstalkerLiveOwner(PlayState* play) {
    Player* p=sNightstalker.owner;
    return p&&p==GET_PLAYER(play)&&NightstalkerActive(p)&&NightstalkerRoomReady(play)&&
        sNightstalker.canAct&&NightstalkerCanAct(play,p)&&!(play->state.input[0].cur.button&BTN_L);
}
int Nightstalker_CollisionTargetAllowed(PlayState* play,Collider* at,Actor* target) {
    for(int i=0;i<NIGHT_STRIKES;++i){
        NightstalkerStrike* s=&sNightstalker.strikes[i];
        if(at!=&s->hit.base)continue;
        return NightstalkerStrikeAllowed(s->registered,s->frame,play->gameplayFrames,
            NightstalkerLiveOwner(play),NightstalkerRoomReady(play),
            target&&target==s->intended&&target->id==s->id,target&&NightstalkerEnemy(play,target));
    }
    /* Veil only ignores ordinary eligible hostile AT->local-player
     * contacts during the held, short window. Room hazards, scripted damage,
     * boss mechanics, enemy attacks on other actors and all other AC remain native. */
    Player* p=GET_PLAYER(play);
    if(p&&target==&p->actor&&at&&at->actor&&at->actor!=target){
        return NightstalkerPhaseCollisionAllowed(NightstalkerLiveOwner(play),NightstalkerRoomReady(play),
            NightstalkerVeilProtects(&sNightstalker.actions,!!(play->state.input[0].cur.button&BTN_R)),
            1,NightstalkerEnemy(play,at->actor));
    }
    return 1;
}
int Nightstalker_CollisionOverlapAllowed(PlayState* play,Actor* left,Actor* right) {
    Player* p=GET_PLAYER(play);
    if(!p||!left||!right)return 1;
    Actor* other=left==&p->actor?right:right==&p->actor?left:NULL;
    return NightstalkerPhaseCollisionAllowed(NightstalkerLiveOwner(play),NightstalkerRoomReady(play),
        NightstalkerDashMoving(&sNightstalker.actions),other!=NULL,other&&NightstalkerEnemy(play,other));
}
/* Safe sweep across native scene collision. We sample the actual footprint
 * and floor along the proposed segment, reject door edges and check wall
 * clearance at foot/waist/shoulder. The dash itself uses the native mover. */
static int NightstalkerPath(PlayState* play,Player* p,Vec3f from,Vec3f to) {
    if(!NightstalkerRoomReady(play)||!LuminaryDoorClear(play,from,to))return 0;
    Vec3f delta=LuminaryDelta(to,from);delta.y=0;
    f32 len=LuminaryLength(delta),h=Player_GetHeight(p);
    if(len<0.1f||len>NIGHT_AMBUSH_RANGE||fabsf(to.y-from.y)>8.0f)return 0;
    Vec3f dir=LuminaryNormalize(delta,(Vec3f){0,0,1}),side={dir.z,0,-dir.x};
    f32 radius=h*0.23f>12.0f?h*0.23f:12.0f;
    for(int k=-1;k<=1;++k){
        Vec3f a=LuminaryAdd(from,side,radius*k),b=LuminaryAdd(to,side,radius*k);
        for(int j=0;j<=2;++j){
            Vec3f l=a,r=b;l.y+=6.0f+j*(h-8.0f)*0.5f;r.y+=6.0f+j*(h-8.0f)*0.5f;
            if(!LuminaryLineClear(play,l,r))return 0;
        }
        for(int i=1,n=(int)(len/12.0f)+1;i<=n;++i){
            Vec3f sample=LuminaryAdd(a,dir,len*i/n);
            sample.y=from.y+(to.y-from.y)*i/n;
            if(!ZephyrDryFloor(play,sample,7.0f))return 0;
        }
    }
    return 1;
}
static int NightstalkerRegisterStrike(PlayState* play,Player* p,Actor* target,int index,int burst) {
    NightstalkerStrike* s=&sNightstalker.strikes[index];
    if(s->registered||(s->frame==play->gameplayFrames&&s->hit.base.actor))return 0;
    Vec3f center=target->focus.pos;
    if(LuminaryLength(LuminaryDelta(center,target->world.pos))>75.0f)center=target->world.pos;
    if(fabsf(center.x)>32720.0f||fabsf(center.y)>32720.0f||fabsf(center.z)>32720.0f)return 0;
#ifdef HYDRO_HOST_MM
    ColliderCylinderInit init={
        {COL_MATERIAL_NONE,AT_ON|AT_TYPE_PLAYER,AC_NONE,OC1_NONE,OC2_NONE,COLSHAPE_CYLINDER},
        {ELEM_MATERIAL_UNK2,{DMG_SWORD,0,2},{0,0,0},ATELEM_ON|ATELEM_SFX_NORMAL,ACELEM_NONE,OCELEM_NONE},
        {22,44,0,{0,0,0}}
    };
    Collider_InitAndSetCylinder(play,&s->hit,&p->actor,&init);
#else
    ColliderCylinderInit init={
        {COLTYPE_NONE,AT_ON|AT_TYPE_PLAYER,AC_NONE,OC1_NONE,OC2_NONE,COLSHAPE_CYLINDER},
        {ELEMTYPE_UNK1,{DMG_SLASH_KOKIRI,0,2},{0,0,0},TOUCH_ON,BUMP_NONE,OCELEM_NONE},
        {22,44,0,{0,0,0}}
    };
    Collider_InitCylinder(play,&s->hit);
    Collider_SetCylinder(play,&s->hit,&p->actor,&init);
#endif
    (void)burst; /* Broader radius, not stacked damage; the native sword damage table owns damage. */
    s->hit.dim.pos.x=(s16)center.x;s->hit.dim.pos.y=(s16)(center.y-22.0f);s->hit.dim.pos.z=(s16)center.z;
    s->frame=play->gameplayFrames;s->id=target->id;s->intended=target;
    if(CollisionCheck_SetAT(play,&play->colChkCtx,&s->hit.base)<0){
        s->hit.base.atFlags&=~AT_ON;s->intended=NULL;return 0;
    }
    s->registered=1;return 1;
}
static void NightstalkerStrikeEnemies(PlayState* play,Player* p,int burst) {
    Vec3f origin=p->actor.world.pos,forward=ZephyrDir(p->actor.shape.rot.y);
    int scanned=0,struck=0;
    /* One native sword hit per eligible enemy. No marks or detonation,
     * knockback displacement, boss manipulation, or special switch flags. */
    for(Actor* target=ZephyrFirstEnemy(play);target&&struck<NIGHT_STRIKES&&scanned++<NIGHT_SCAN_LIMIT;target=target->next){
        if(!NightstalkerEnemy(play,target))continue;
        Vec3f d=LuminaryDelta(target->world.pos,origin);
        if(fabsf(d.y)>Player_GetHeight(p)*0.85f)continue;
        d.y=0;f32 distance=LuminaryLength(d);
        if(distance>(burst?92.0f:74.0f))continue;
        Vec3f dir=LuminaryNormalize(d,forward);
        if(!burst&&dir.x*forward.x+dir.z*forward.z<0.38f)continue;
        Vec3f a=origin,b=target->world.pos;
        if(!LuminaryDoorClear(play,a,b))continue;
        a.y+=Player_GetHeight(p)*0.48f;b.y+=Player_GetHeight(p)*0.48f;
        if(!LuminaryLineClear(play,a,b))continue;
        if(NightstalkerRegisterStrike(play,p,target,struck,burst))++struck;
    }
    /* Claw is a hard, short slash; Umbral Rupture has a distinctly
     * resonant burst instead of reusing the wind spell. */
    Player_PlaySfx(p,burst?NA_SE_IT_DM_RING_EXPLOSION:NA_SE_IT_SWORD_SWING_HARD);
}
static int NightstalkerSingleRoom(PlayState* play) {
#ifdef HYDRO_HOST_MM
    return play->roomList.count==1;
#else
    return play->numRooms==1;
#endif
}
static int NightstalkerAmbushPoint(PlayState* play,Player* p,Actor* target,Vec3f* out) {
    if(!NightstalkerEnemy(play,target)||!NightstalkerSingleRoom(play)||
       !NightstalkerRoomReady(play)||!NightstalkerCanAct(play,p))return 0;
    Vec3f src=p->actor.world.pos,center=target->world.pos;
    if(LuminaryLength(LuminaryDelta(center,src))>115.0f||fabsf(center.y-src.y)>8.0f)return 0;
    Vec3f forward=ZephyrDir(target->shape.rot.y);
    /* Stand behind the target's actual facing rather than the camera.
     * Do not warp into an occupied landing, water, a door, an unloaded
     * room, a dynamic platform, or across a progression-sensitive gap. */
    for(int d=48;d<=64;d+=8){
        Vec3f candidate=LuminaryAdd(center,forward,-(f32)d);
        if(LuminaryValidateTargetContext(play,p,candidate,out,0,sNightstalker.play,sNightstalker.room,1,20.0f,NIGHT_AMBUSH_RANGE)&&
           NightstalkerAmbushAllowed(1,NightstalkerRoomReady(play),NightstalkerSingleRoom(play),1,
               NightstalkerPath(play,p,src,*out),1,LuminaryDestinationFree(play,p,*out)))return 1;
    }
    return 0;
}
static int NightstalkerPrepareAmbush(PlayState* play,Player* p) {
    /* Resolve focus against the live enemy list, never dereference a
     * focus pointer after it may have been deleted by native actors. */
    Actor* focus=NightstalkerNativeTarget(p);int scanned=0;
    for(Actor* a=ZephyrFirstEnemy(play);a&&scanned++<NIGHT_SCAN_LIMIT;a=a->next){
        if(a!=focus)continue;
        if(!NightstalkerAmbushPoint(play,p,a,&sNightstalker.blinkTo))break;
        sNightstalker.ambushTarget=a;sNightstalker.targetId=a->id;
        sNightstalker.blinkFrom=p->actor.world.pos;sNightstalker.ambushValid=1;return 1;
    }
    sNightstalker.ambushValid=0;sNightstalker.ambushTarget=NULL;return 0;
}
static int NightstalkerLandAmbush(PlayState* play,Player* p) {
    Actor* a=NightstalkerLiveTarget(play,sNightstalker.ambushTarget,sNightstalker.targetId);
    Vec3f target;
    if(!sNightstalker.ambushValid||!a||NightstalkerNativeTarget(p)!=a||
       LuminaryLength(LuminaryDelta(p->actor.world.pos,sNightstalker.blinkFrom))>8.0f||
       !NightstalkerAmbushPoint(play,p,a,&target))return 0;
    extern void SwitchHook_ShiftActorColliders(PlayState*,Actor*,Vec3f*);
    Vec3f delta=LuminaryDelta(target,p->actor.world.pos);
    SwitchHook_ShiftActorColliders(play,&p->actor,&delta);
    /* The ONLY direct position write is this revalidated single-room blink.
     * Native movement, collision and actor state rebuild immediately after. */
    p->actor.world.pos=p->actor.prevPos=target;
    p->actor.velocity=(Vec3f){0,0,0};
#ifdef HYDRO_HOST_MM
    p->actor.speed=0;
#else
    p->actor.speedXZ=0;
#endif
    s16 yaw=Math_Vec3f_Yaw(&target,&a->world.pos);
    p->actor.world.rot.y=p->actor.shape.rot.y=p->yaw=yaw;
    p->fallDistance=0;p->fallStartHeight=(s16)target.y;
    sNightstalker.blinkTo=target;sNightstalker.ambushTarget=NULL;
    SoundSource_PlaySfxAtFixedWorldPos(play,&target,24,NA_SE_EV_FANTOM_WARP_S2);
    return 1;
}
static void NightstalkerFilter(Input* pad,u32 mask) {
    sNightstalker.filtered=1;sNightstalker.filteredMask=mask;
    sNightstalker.savedCur=pad->cur.button;sNightstalker.savedPress=pad->press.button;sNightstalker.savedRel=pad->rel.button;
    pad->cur.button&=~mask;pad->press.button&=~mask;pad->rel.button&=~mask;
}
static Vec3f NightstalkerHand(Player* p,int side) {
    Vec3f base=p->actor.world.pos,hand=p->bodyPartsPos[side?PLAYER_BODYPART_R_HAND:PLAYER_BODYPART_L_HAND];
    f32 h=Player_GetHeight(p);
    if(LuminaryLength(LuminaryDelta(hand,base))>h*1.5f||hand.y<base.y+h*.22f){
        Vec3f dir=ZephyrDir(p->actor.shape.rot.y);Vec3f lateral={dir.z,0,-dir.x};
        hand=LuminaryAdd(base,lateral,(side?1:-1)*h*.25f);hand=LuminaryAdd(hand,dir,h*.24f);hand.y+=h*.72f;
    }
    return hand;
}
static void NightstalkerTrackSwipe(Player* p) {
    NightstalkerActions* a=&sNightstalker.actions;
    if(a->phase!=NIGHTSTALKER_SLASH){sNightstalker.trailCount=0;return;}
    if(a->ticks<5)return;
    Vec3f center=p->actor.world.pos;center.y+=Player_GetHeight(p)*.67f;
    Vec3f hand=NightstalkerHand(p,a->side);
    Vec3f tip=LuminaryAdd(hand,LuminaryNormalize(LuminaryDelta(hand,center),ZephyrDir(p->actor.shape.rot.y)),17.0f);
    if(sNightstalker.trailCount==10){
        for(int i=0;i<9;++i)sNightstalker.trail[i]=sNightstalker.trail[i+1];
        sNightstalker.trailCount=9;
    }
    sNightstalker.trail[sNightstalker.trailCount++]=tip;
}
/* Phantom resonance only during the actual Veil window, tied to held R.
 * A fade beat is emitted once on leaving that window during valid gameplay;
 * interruptions/reset simply stop the dedicated loop. */
static void NightstalkerUpdateAudio(PlayState* play,Player* p,int wasProtected) {
    if(NightstalkerVeilProtects(&sNightstalker.actions,sNightstalker.veilHeld)){
        Vec3f pos=p->actor.world.pos;pos.y+=Player_GetHeight(p)*.52f;
        MedallionLoop_Update(play,&sNightstalker.veilSound,&pos,NA_SE_EV_FANTOM_WARP_L2,.32f);
    }else{
        MedallionLoop_Stop(&sNightstalker.veilSound);
        if(wasProtected)Player_PlaySfx(p,NA_SE_EN_PO_DISAPPEAR);
    }
}
static void NightstalkerBeginInput(PlayState* play,Player* p) {
    if(p!=GET_PLAYER(play)||sNightstalker.owner!=p)return;
    if(!NightstalkerRoomReady(play)||!NightstalkerActive(p)||(p->stateFlags1&PLAYER_STATE1_DEAD)){
        NightstalkerReset(p);return;
    }
    Input* pad=&play->state.input[0];
    int allowed=HydroControls(play,p)&&Player_BanjoHasGameplayInput(play,p);
    sNightstalker.firstPerson=HydroFirstPerson(play);
    u32 exitButton=0;
    if(allowed&&!(pad->cur.button&BTN_L)){
#ifdef HYDRO_HOST_MM
        for(int i=1;i<4;++i)if((pad->press.button&sPlayerItemButtons[i])&&
            Player_GetItemOnButton(play,p,(EquipSlot)i)==ITEM_MEDALLION_SHADOW)exitButton|=sPlayerItemButtons[i];
        if(CVarGetInteger("gEnhancements.Dpad.DpadEquips",0))
            for(int i=0;i<4;++i)if((pad->press.button&sDpadItemButtons[i])&&
                Player_Dpad_GetItemOnButton(play,p,(DpadEquipSlot)i)==ITEM_MEDALLION_SHADOW)exitButton|=sDpadItemButtons[i];
#else
        const u16 buttons[]={BTN_B,BTN_CLEFT,BTN_CDOWN,BTN_CRIGHT,BTN_DUP,BTN_DDOWN,BTN_DLEFT,BTN_DRIGHT};
        for(int i=1;i<8;++i)if((pad->press.button&buttons[i])&&Player_GetItemOnButton(play,i)==ITEM_MEDALLION_SHADOW)
            exitButton|=buttons[i];
#endif
    }
    if(exitButton){Player_PlaySfx(p,NA_SE_EN_PO_DISAPPEAR);NightstalkerReset(p);NightstalkerFilter(pad,exitButton|BTN_B|BTN_R);return;}
    int interrupted=play->state.frames-sNightstalker.lastFrame>1||LuminaryHealth()<sNightstalker.health||
                    (p->cylinder.base.acFlags&AC_HIT);
    sNightstalker.lastFrame=play->state.frames;sNightstalker.health=LuminaryHealth();
    sNightstalker.canAct=allowed&&!interrupted&&!(pad->cur.button&BTN_L)&&NightstalkerCanAct(play,p);
    int wasProtected=NightstalkerVeilProtects(&sNightstalker.actions,sNightstalker.veilHeld);
    sNightstalker.veilHeld=!!(pad->cur.button&BTN_R);
    NightstalkerStopStrikes();
    NightstalkerActions before=sNightstalker.actions;
    unsigned event=NightstalkerActions_Tick(&sNightstalker.actions,sNightstalker.canAct,
        !!(pad->cur.button&BTN_B),!!(pad->press.button&BTN_B),!!(pad->rel.button&BTN_B),
        !!(pad->cur.button&BTN_R),!!(pad->press.button&BTN_R),!!(pad->rel.button&BTN_R),!!(pad->cur.button&BTN_Z));
    if(!sNightstalker.canAct){NightstalkerCancel();return;}
    if(before.phase!=sNightstalker.actions.phase){
        sNightstalker.previousCharge=before.phase==NIGHTSTALKER_B_PENDING&&
            sNightstalker.actions.phase==NIGHTSTALKER_SLASH?before.ticks:0;
        if(sNightstalker.actions.phase!=NIGHTSTALKER_AMBUSH){sNightstalker.ambushTarget=NULL;sNightstalker.ambushValid=0;}
        if(sNightstalker.actions.phase!=NIGHTSTALKER_SLASH)sNightstalker.trailCount=0;
    }
    if(sNightstalker.actions.phase==NIGHTSTALKER_B_PENDING&&
       sNightstalker.actions.ticks==NIGHTSTALKER_CHARGE_START&&before.ticks<NIGHTSTALKER_CHARGE_START)
        Player_PlaySfx(p,NA_SE_EV_RED_EYE);
    if(event==NIGHTSTALKER_CLAW||event==NIGHTSTALKER_BURST)NightstalkerStrikeEnemies(play,p,event==NIGHTSTALKER_BURST);
    if(event==NIGHTSTALKER_DASH_START){
        f32 mag;s16 yaw;
#ifdef HYDRO_HOST_MM
        Lib_GetControlStickData(&mag,&yaw,pad);
#else
        func_80077D10(&mag,&yaw,pad);
#endif
        yaw=(s16)(yaw+Camera_GetInputDirYaw(GET_ACTIVE_CAM(play)));
        if(mag<8.0f)yaw=p->actor.shape.rot.y;
        sNightstalker.dashYaw=yaw;
        Vec3f from=p->actor.world.pos,to=LuminaryAdd(from,ZephyrDir(yaw),NIGHT_DASH_RANGE);
        if(!NightstalkerPath(play,p,from,to)||!LuminaryDestinationFree(play,p,to)){
            NightstalkerCancel();LuminaryError();
        }else Player_PlaySfx(p,NA_SE_EN_PO_DISAPPEAR);
    }
    if(event==NIGHTSTALKER_VEIL_START)Player_PlaySfx(p,NA_SE_EV_RED_EYE);
    if(event==NIGHTSTALKER_AMBUSH_START){
        if(!NightstalkerPrepareAmbush(play,p)){NightstalkerCancel();LuminaryError();}
        else Player_PlaySfx(p,NA_SE_EN_PO_DISAPPEAR);
    }
    if(event==NIGHTSTALKER_AMBUSH_LAND&&!NightstalkerLandAmbush(play,p)){
        NightstalkerCancel();LuminaryError();
    }
    NightstalkerUpdateAudio(play,p,wasProtected);
    NightstalkerTrackSwipe(p);
    /* No A/Z or C-item interception, no first-person controls. Native
     * context interactions, minigames, elemental L and nonhuman modes pass. */
    NightstalkerFilter(pad,BTN_B|BTN_R);
}
static void NightstalkerEndInput(PlayState* play,Player* p) {
    if(!sNightstalker.filtered||p!=GET_PLAYER(play))return;
    Input* pad=&play->state.input[0];
    pad->cur.button=(pad->cur.button&~sNightstalker.filteredMask)|(sNightstalker.savedCur&sNightstalker.filteredMask);
    pad->press.button=(pad->press.button&~sNightstalker.filteredMask)|(sNightstalker.savedPress&sNightstalker.filteredMask);
    pad->rel.button=(pad->rel.button&~sNightstalker.filteredMask)|(sNightstalker.savedRel&sNightstalker.filteredMask);
    sNightstalker.filtered=0;
}
static void NightstalkerBeforeMove(PlayState* play,Player* p) {
    if(!NightstalkerLiveOwner(play)||p!=sNightstalker.owner)return;
    NightstalkerActions* a=&sNightstalker.actions;
    int moving=NightstalkerDashMoving(a);
    int lunge=a->phase==NIGHTSTALKER_SLASH&&a->ticks>=9&&a->ticks<=13;
    int stationary=a->phase==NIGHTSTALKER_ACTIVATE||a->phase==NIGHTSTALKER_SLASH||
        a->phase==NIGHTSTALKER_RUPTURE||a->phase==NIGHTSTALKER_DASH||a->phase==NIGHTSTALKER_VEIL||
        a->phase==NIGHTSTALKER_AMBUSH||(a->phase==NIGHTSTALKER_B_PENDING&&a->ticks>=NIGHTSTALKER_CHARGE_START);
    if(!stationary)return;
    f32 speed=moving?NIGHT_DASH_SPEED:lunge?2.5f:0.0f;
    s16 yaw=moving?sNightstalker.dashYaw:p->actor.shape.rot.y;
    if(speed>0.0f){
        Vec3f from=p->actor.world.pos,to=LuminaryAdd(from,ZephyrDir(yaw),speed+4.0f);
        if(!NightstalkerPath(play,p,from,to)){
            if(moving)NightstalkerCancel();
            speed=0.0f;
        }
    }
#ifdef HYDRO_HOST_MM
    p->actor.speed=speed;
#else
    p->actor.speedXZ=speed;
#endif
    if(moving&&speed>0.0f)p->actor.world.rot.y=p->actor.shape.rot.y=p->yaw=yaw;
    /* Native velocity/position integration and background collision follow. */
}

/* Native 20 Hz local rotations extracted from the approved R3, including
 * hips, chest, both legs/feet, upper/forearms and both hand joints. Root
 * translation remains native; no world-space hand quaternion reinterpretation. */
static s16 NightstalkerBlendAngle(s16 a,s16 b,f32 w) {
    return (s16)(a+(s32)((s16)(b-a)*w));
}
static const Vec3s* NightstalkerPose(const NightstalkerActions* a,f32* weight) {
    int n=a->ticks;
    *weight=1.0f;
#define NIGHT_FRAME(name) sNightstalker##name##Frames[n<(int)(sizeof(sNightstalker##name##Frames)/sizeof(sNightstalker##name##Frames[0]))?n:(int)(sizeof(sNightstalker##name##Frames)/sizeof(sNightstalker##name##Frames[0]))-1]
    switch(a->phase){
        case NIGHTSTALKER_ACTIVATE:
            *weight=LuminarySmooth(n/4.0f)*LuminarySmooth((NIGHTSTALKER_ACTIVATE_TICKS-n)/5.0f);
            return NIGHT_FRAME(Activate);
        case NIGHTSTALKER_B_PENDING:
            if(n<NIGHTSTALKER_CHARGE_START)return NULL;
            n-=NIGHTSTALKER_CHARGE_START;*weight=LuminarySmooth((n+1)/5.0f);
            return NIGHT_FRAME(Gather);
        case NIGHTSTALKER_SLASH:
            *weight=LuminarySmooth((n+1)/4.0f)*LuminarySmooth((NIGHTSTALKER_SLASH_TICKS-n)/5.0f);
            if(a->side)return NIGHT_FRAME(SlashL);
            return NIGHT_FRAME(SlashR);
        case NIGHTSTALKER_RUPTURE:
            *weight=LuminarySmooth((NIGHTSTALKER_RUPTURE_TICKS-n)/4.0f);return NIGHT_FRAME(Rupture);
        case NIGHTSTALKER_DASH:
            *weight=LuminarySmooth((n+1)/4.0f)*LuminarySmooth((NIGHTSTALKER_DASH_TICKS-n)/5.0f);return NIGHT_FRAME(Dash);
        case NIGHTSTALKER_VEIL:
            *weight=LuminarySmooth((n+1)/4.0f)*LuminarySmooth((NIGHTSTALKER_VEIL_TICKS-n)/4.0f);return NIGHT_FRAME(Veil);
        case NIGHTSTALKER_AMBUSH:
            *weight=LuminarySmooth((n+1)/4.0f)*LuminarySmooth((NIGHTSTALKER_AMBUSH_TICKS-n)/4.0f);return NIGHT_FRAME(Ambush);
        default:return NULL;
    }
#undef NIGHT_FRAME
}
void Nightstalker_PoseLimb(Player* p,int limb,Vec3s* rot) {
    if(!NightstalkerActive(p)||!sNightstalker.canAct||sNightstalker.firstPerson)return;
    f32 weight;
    const Vec3s* pose=NightstalkerPose(&sNightstalker.actions,&weight);
    if(!pose)return;
    for(int i=0;i<(int)sizeof(sNightstalkerPoseLimbs);++i)if(limb==sNightstalkerPoseLimbs[i]){
        Vec3s target=pose[i];
        if(sNightstalker.actions.phase==NIGHTSTALKER_SLASH&&sNightstalker.actions.ticks<4&&
           sNightstalker.previousCharge>=NIGHTSTALKER_CHARGE_START){
            NightstalkerActions old=sNightstalker.actions;old.phase=NIGHTSTALKER_B_PENDING;old.ticks=sNightstalker.previousCharge;
            f32 oldWeight;const Vec3s* previous=NightstalkerPose(&old,&oldWeight);
            if(previous){
                f32 t=LuminarySmooth(sNightstalker.actions.ticks/4.0f);
                target.x=NightstalkerBlendAngle(previous[i].x,target.x,t);
                target.y=NightstalkerBlendAngle(previous[i].y,target.y,t);
                target.z=NightstalkerBlendAngle(previous[i].z,target.z,t);
                weight=oldWeight+(weight-oldWeight)*t;
            }
        }
        rot->x=NightstalkerBlendAngle(rot->x,target.x,weight);
        rot->y=NightstalkerBlendAngle(rot->y,target.y,weight);
        rot->z=NightstalkerBlendAngle(rot->z,target.z,weight);
        return;
    }
}

/* Bounded camera-facing ink strips. All effect state is read-only here;
 * gameplay and actual trail sampling are driven from BeginInput. */
static const u8 sNightstalkerDrawKeys[20]={0};
static void NightstalkerInkStrip(PlayState* play,Gfx** dl,Vec3f* points,int count,f32 width,u8 alpha,int crimson,int key) {
    if(!alpha||count<2||count>10)return;
    Vtx* v=LuminaryAllocVtx(play->state.gfxCtx,count*3);
    if(!v)return;
    Vec3f origin=points[0],cam=Play_GetCamera(play,CAM_ID_MAIN)->eye;
    for(int i=0;i<count;++i){
        f32 u=i/(f32)(count-1),bell=Math_SinS((s16)(s32)(u*32768.0f));
        Vec3f tangent=LuminaryDelta(points[i<count-1?i+1:i],points[i>0?i-1:i]);
        Vec3f view=LuminaryDelta(cam,points[i]);
        Vec3f side=LuminaryNormalize((Vec3f){tangent.y*view.z-tangent.z*view.y,tangent.z*view.x-tangent.x*view.z,
            tangent.x*view.y-tangent.y*view.x},(Vec3f){1,0,0});
        for(int j=0;j<3;++j){
            Vec3f q=LuminaryDelta(LuminaryAdd(points[i],side,(j-1)*width*(.1f+.9f*bell)),origin);
            v[i*3+j]=(Vtx)VTX((s16)q.x,(s16)q.y,(s16)q.z,0,0,crimson?134:17,crimson?18:14,crimson?29:23,
                j==1?(u8)(alpha*bell):0);
        }
    }
    FrameInterpolation_RecordOpenChild(&sNightstalkerDrawKeys[key],0);
    Matrix_Translate(origin.x,origin.y,origin.z,MTXMODE_NEW);
    if(LuminaryMatrix(play,dl)){
        gSPVertex((*dl)++,(uintptr_t)v,count*3,0);
        for(int i=0;i<count-1;++i)for(int j=0;j<2;++j){
            int k=i*3+j;gSP2Triangles((*dl)++,k,k+1,k+4,0,k,k+4,k+3,0);
        }
        gSPPopMatrix((*dl)++,G_MTX_MODELVIEW);
    }
    FrameInterpolation_RecordCloseChild();
}
static void NightstalkerPoof(PlayState* play,Gfx** dl,Vec3f base,f32 h,s16 phase,u8 alpha,int key) {
    Vec3f points[10];
    for(int i=0;i<10;++i){
        f32 u=i/9.0f;
        s16 a=phase+(s16)(u*0x4900);
        f32 r=h*(.20f+.13f*u+.035f*Math_SinS((s16)(phase+u*0xA000)));
        points[i]=(Vec3f){base.x+r*Math_SinS(a),base.y+h*u,base.z+r*Math_CosS(a)};
    }
    NightstalkerInkStrip(play,dl,points,10,h*.115f,alpha,0,key);
}
static void NightstalkerDraw(PlayState* play,Player* p,int localBody) {
    if(!localBody||p!=GET_PLAYER(play)||!NightstalkerActive(p)||sNightstalker.firstPerson||p->actor.scale.y<=0.0f)return;
    GraphicsContext* gfxCtx=play->state.gfxCtx;
    uintptr_t head=(uintptr_t)gfxCtx->polyXlu.p,tail=(uintptr_t)gfxCtx->polyXlu.d;
    if(!head||tail<head||tail-head<16384)return;
    OPEN_DISPS(gfxCtx);
#ifdef HYDRO_HOST_MM
    Gfx_SetupDL25_Xlu(gfxCtx);
#else
    Gfx_SetupDL_25Xlu(gfxCtx);
#endif
    gDPPipeSync(POLY_XLU_DISP++);
    gDPSetCycleType(POLY_XLU_DISP++,G_CYC_1CYCLE);
    gDPSetRenderMode(POLY_XLU_DISP++,G_RM_ZB_XLU_SURF,G_RM_ZB_XLU_SURF2);
    gDPSetCombineMode(POLY_XLU_DISP++,G_CC_SHADE,G_CC_SHADE);
    gSPTexture(POLY_XLU_DISP++,0,0,0,G_TX_RENDERTILE,G_OFF);
    gSPClearGeometryMode(POLY_XLU_DISP++,G_LIGHTING|G_CULL_BOTH|G_FOG|G_TEXTURE_GEN);
    Matrix_Push();
    Vec3f base=p->actor.world.pos;
    f32 h=Player_GetHeight(p);NightstalkerActions* a=&sNightstalker.actions;
    s16 phase=(s16)(play->gameplayFrames*0xA00u);
    int material=NightstalkerMaterialPhase(p);
    if(a->phase==NIGHTSTALKER_ACTIVATE||material){
        u8 opacity=material?185:170;
        for(int i=0;i<3;++i)NightstalkerPoof(play,&POLY_XLU_DISP,base,h,phase+i*0x5555,opacity,i);
    }else if(NightstalkerBodyReady(p)){
        for(int i=0;i<2;++i)NightstalkerPoof(play,&POLY_XLU_DISP,base,h*.87f,phase+i*0x8000,90,i);
    }
    if(a->phase==NIGHTSTALKER_SLASH&&a->ticks>=9&&sNightstalker.trailCount>=2){
        f32 w=LuminarySmooth((a->ticks-8)/4.0f)*LuminarySmooth((NIGHTSTALKER_SLASH_TICKS-a->ticks)/7.0f);
        NightstalkerInkStrip(play,&POLY_XLU_DISP,sNightstalker.trail,sNightstalker.trailCount,7.5f,(u8)(220*w),0,4);
        NightstalkerInkStrip(play,&POLY_XLU_DISP,sNightstalker.trail,sNightstalker.trailCount,1.5f,(u8)(175*w),1,5);
    }
    if(a->phase==NIGHTSTALKER_B_PENDING&&a->ticks>=NIGHTSTALKER_CHARGE_START){
        Vec3f hand=NightstalkerHand(p,0);hand.y+=5.0f;
        f32 w=LuminarySmooth((a->ticks-NIGHTSTALKER_CHARGE_START+1)/(f32)(NIGHTSTALKER_CHARGE_READY-NIGHTSTALKER_CHARGE_START));
        for(int k=0;k<3;++k){
            Vec3f points[10];
            for(int i=0;i<10;++i){
                f32 u=i/9.0f,r=h*.38f*(1-u);
                s16 s=phase+k*0x5555+(s16)(u*0x6000);
                points[i]=(Vec3f){hand.x+r*Math_SinS(s),hand.y-h*.52f*(1-u),hand.z+r*Math_CosS(s)};
            }
            NightstalkerInkStrip(play,&POLY_XLU_DISP,points,10,3.5f,(u8)(180*w),0,6+k);
        }
    }
    if(a->phase==NIGHTSTALKER_RUPTURE&&a->ticks>=NIGHTSTALKER_RUPTURE_HIT){
        f32 u=(a->ticks-NIGHTSTALKER_RUPTURE_HIT)/(f32)(NIGHTSTALKER_RUPTURE_TICKS-NIGHTSTALKER_RUPTURE_HIT);
        f32 r=18.0f+u*78.0f;u8 alpha=(u8)(205*(1-u));
        for(int j=0;j<4;++j){
            Vec3f points[10];
            for(int i=0;i<10;++i){
                s16 th=(s16)(j*0x4000+i*0x1C00/9+phase/8);
                points[i]=(Vec3f){base.x+r*Math_SinS(th),base.y+h*.15f*(1-u),base.z+r*Math_CosS(th)};
            }
            NightstalkerInkStrip(play,&POLY_XLU_DISP,points,10,6.0f,alpha,0,9+j);
            NightstalkerInkStrip(play,&POLY_XLU_DISP,points,10,1.2f,alpha,1,13+j);
        }
    }
    if(a->phase==NIGHTSTALKER_AMBUSH&&sNightstalker.ambushValid&&a->ticks>=NIGHTSTALKER_AMBUSH_WARP){
        NightstalkerPoof(play,&POLY_XLU_DISP,sNightstalker.blinkFrom,h,phase,120,17);
    }
    Matrix_Pop();
#ifdef HYDRO_HOST_MM
    Gfx_SetupDL25_Xlu(gfxCtx);
#else
    Gfx_SetupDL_25Xlu(gfxCtx);
#endif
    CLOSE_DISPS(gfxCtx);
}
#undef NIGHT_STRIKES
#undef NIGHT_SCAN_LIMIT
#undef NIGHT_DASH_SPEED
#undef NIGHT_DASH_RANGE
#undef NIGHT_AMBUSH_RANGE
