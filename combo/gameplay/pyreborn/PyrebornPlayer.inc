/* Original Pyreborn normal-player alternative, shared by both native hosts.
 * Room-lifetime state only. Fire damage uses scoped native AT/AC, never a
 * free-standing spell actor, switch writes, or environmental fire collision. */
#include "combo/gameplay/pyreborn/PyrebornActions.h"
#include "combo/gameplay/pyreborn/PyrebornPoseFrames.h"
#include "combo/gameplay/pyreborn/PyrebornFlameFrames.h"
#define PYRE_STRIKES 6
#define PYRE_SCAN_LIMIT 64
#define PYRE_ERUPTION_RANGE 148.0f
#define PYRE_WALL_DISTANCE 72.0f
#define PYRE_WALL_STEP 22.0f
#define PYRE_TRAIL_RADIUS 26.0f
#define PYRE_WALL_RADIUS 28.0f
typedef struct {
    ColliderCylinder hit;
    Actor* intended;
    s16 id;
    u32 frame;
    u8 registered;
} PyrebornStrike;
typedef struct {Vec3f pos;u8 life;} PyrebornFire;
static struct {
    PlayState* play;
    Player* owner;
    PyrebornActions actions;
    MedallionLoop chargeSound,fireSound;
    PyrebornStrike strikes[PYRE_STRIKES];
    PyrebornFire trail[PYREBORN_CINDER_MAX],wall[PYREBORN_WALL_MAX];
    Vec3f wallPreview[PYREBORN_WALL_MAX],eruption,eruptionPreview,trailLast,lashOrigin,drawOrigin;
    s16 lashYaw;
    s32 room,health;
    u32 lastFrame,filteredMask,savedCur,savedPress,savedRel;
    u8 active,firstPerson,filtered,canAct,wallValid,eruptionValid,eruptionPreviewValid,eruptionLife,trailSampled,previousCharge,previousWallAim;
} sPyreborn;

static int PyrebornOwned(void) {
#ifdef HYDRO_HOST_MM
    return (Nei_Save()->ootQuestItems&(1u<<OOT_QUEST_MEDALLION_FIRE))!=0;
#else
    return CHECK_QUEST_ITEM(QUEST_MEDALLION_FIRE)!=0;
#endif
}
static int PyrebornActive(Player* p) {
    return sPyreborn.active&&sPyreborn.owner==p&&HydroEnabled()&&PyrebornOwned()&&HydroHuman(p);
}
static int PyrebornBodyReady(Player* p) {
    return PyrebornActive(p)&&!sPyreborn.firstPerson&&
        (sPyreborn.actions.phase!=PYREBORN_ACTIVATE||sPyreborn.actions.ticks>=PYREBORN_ACTIVATE_TICKS/2);
}
static int PyrebornRoomReady(PlayState* play) {
    return sPyreborn.play==play&&play->roomCtx.curRoom.num>=0&&play->roomCtx.curRoom.num==sPyreborn.room&&
        !play->roomCtx.status&&play->roomCtx.prevRoom.num<0&&
        play->transitionTrigger==TRANS_TRIGGER_OFF&&play->transitionMode==TRANS_MODE_OFF;
}
static int PyrebornCanAct(PlayState* play,Player* p) {
    return HydroControls(play,p)&&Player_BanjoHasGameplayInput(play,p)&&NightstalkerNativeCanAct(play,p)&&
        !HydroFirstPerson(play)&&LuminaryGrounded(p)&&LuminarySafePoly(play,p->actor.floorPoly,p->actor.floorBgId);
}
static void PyrebornStopStrikes(void) {
    for(int i=0;i<PYRE_STRIKES;++i){
        sPyreborn.strikes[i].hit.base.atFlags&=~AT_ON;
        sPyreborn.strikes[i].registered=0;sPyreborn.strikes[i].intended=NULL;
    }
}
static void PyrebornClearFire(void) {
    MedallionLoop_Stop(&sPyreborn.chargeSound);
    MedallionLoop_Stop(&sPyreborn.fireSound);
    for(int i=0;i<PYREBORN_CINDER_MAX;++i)sPyreborn.trail[i].life=0;
    for(int i=0;i<PYREBORN_WALL_MAX;++i)sPyreborn.wall[i].life=0;
    sPyreborn.wallValid=sPyreborn.eruptionValid=sPyreborn.eruptionPreviewValid=sPyreborn.eruptionLife=sPyreborn.trailSampled=sPyreborn.previousCharge=sPyreborn.previousWallAim=0;
}
static void PyrebornCancel(void) {
    PyrebornActions_Cancel(&sPyreborn.actions);PyrebornStopStrikes();PyrebornClearFire();
}
static void PyrebornReset(Player* p) {
    if(sPyreborn.owner!=p)return;
    PyrebornCancel();sPyreborn.owner=NULL;sPyreborn.play=NULL;sPyreborn.active=sPyreborn.canAct=0;
}
static int PyrebornUseItem(PlayState* play,Player* p,s32 item) {
    if(p!=GET_PLAYER(play)||!HydroEnabled()||(play->state.input[0].cur.button&BTN_L))return 0;
    if(item!=ITEM_MEDALLION_FIRE){
        if (sMedallionExplicitItemUse && item != ITEM_NONE && PyrebornActive(p))
            PyrebornReset(p);
        return 0;
    }
    if(PyrebornActive(p)){Player_PlaySfx(p,NA_SE_EV_BURN_OUT);PyrebornReset(p);return 1;}
    if(!PyrebornOwned()||!PyrebornCanAct(play,p)||play->roomCtx.curRoom.num<0||
       play->roomCtx.status||play->roomCtx.prevRoom.num>=0||play->transitionTrigger!=TRANS_TRIGGER_OFF||
       play->transitionMode!=TRANS_MODE_OFF||!ItemMagic_HasEnough(play,PYREBORN_ENTRY_COST)){
        LuminaryError();return 1; /* alternative never falls through to the stock spell */
    }
    HydroReset(p);LuminaryReset(p);SoulweaverReset(p);ZephyrReset(p);NightstalkerReset(p);
    sPyreborn.play=play;sPyreborn.owner=p;sPyreborn.active=sPyreborn.canAct=1;
    sPyreborn.room=play->roomCtx.curRoom.num;sPyreborn.lastFrame=play->state.frames;sPyreborn.health=LuminaryHealth();
    sPyreborn.drawOrigin=p->actor.world.pos; /* immutable for this active room */
    sPyreborn.firstPerson=0;PyrebornClearFire();PyrebornStopStrikes();
    ItemMagic_Consume(play,PYREBORN_ENTRY_COST);
    PyrebornActions_Enter(&sPyreborn.actions);
    Player_PlaySfx(p,NA_SE_PL_MAGIC_FIRE);Player_UseItem(play,p,ITEM_NONE);
    return 1;
}
static int PyrebornEnemy(PlayState* play,Actor* a) {return ZephyrEnemy(play,a);}
static int PyrebornLiveOwner(PlayState* play) {
    Player* p=sPyreborn.owner;
    return p&&p==GET_PLAYER(play)&&PyrebornActive(p)&&PyrebornRoomReady(play)&&sPyreborn.canAct&&
        PyrebornCanAct(play,p)&&!(play->state.input[0].cur.button&BTN_L);
}
int Pyreborn_CollisionTargetAllowed(PlayState* play,Collider* at,Actor* target) {
    for(int i=0;i<PYRE_STRIKES;++i){
        PyrebornStrike* s=&sPyreborn.strikes[i];
        if(at!=&s->hit.base)continue;
        return PyrebornStrikeAllowed(s->registered,s->frame,play->gameplayFrames,PyrebornLiveOwner(play),PyrebornRoomReady(play),
            target&&target==s->intended&&target->id==s->id,target&&PyrebornEnemy(play,target));
    }
    return 1;
}
/* Resolve ordinary static, dry floor and actual line-of-sight, not a lava,
 * switch, conveyor or room-exit surface. Fire never changes player mobility. */
static int PyrebornGround(PlayState* play,Vec3f candidate,Vec3f* out) {
    if(!PyrebornRoomReady(play))return 0;
    Vec3f probe=candidate;probe.y+=15.0f;
    CollisionPoly* floor;s32 id;
    f32 y=LuminaryFloor(play,probe,&floor,&id);
    if(y<=BGCHECK_Y_MIN||fabsf(y-candidate.y)>12.0f||!LuminarySafePoly(play,floor,id))return 0;
    *out=candidate;out->y=y+1.0f;
    return ZephyrDryFloor(play,*out,3.0f);
}
static int PyrebornClear(PlayState* play,Vec3f from,Vec3f to,f32 height) {
    if(!PyrebornRoomReady(play)||!LuminaryDoorClear(play,from,to))return 0;
    from.y+=height;to.y+=height;
    return LuminaryLineClear(play,from,to);
}
static int PyrebornPlacePoint(PlayState* play,Player* p,Vec3f candidate,Vec3f* out,f32 range) {
    Vec3f from=p->actor.world.pos;
    if(LuminaryLength(LuminaryDelta(candidate,from))>range||!PyrebornGround(play,candidate,out))return 0;
    return PyrebornPlacementAllowed(PyrebornLiveOwner(play),PyrebornRoomReady(play),1,1,
        LuminaryDoorClear(play,from,*out),PyrebornClear(play,from,*out,Player_GetHeight(p)*.45f));
}
static int PyrebornPrepareEruption(PlayState* play,Player* p,Vec3f* out) {
    Vec3f src=p->actor.world.pos,point=LuminaryAdd(src,ZephyrDir(p->actor.shape.rot.y),108.0f);
    Actor* focus=NightstalkerNativeTarget(p);
    if(focus){
        int scanned=0,found=0;
        for(Actor* a=ZephyrFirstEnemy(play);a&&scanned++<PYRE_SCAN_LIMIT;a=a->next){
            if(a!=focus)continue;
            if(PyrebornEnemy(play,a)){point=a->world.pos;found=1;}break;
        }
        if(!found)return 0;
    }
    return PyrebornPlacePoint(play,p,point,out,PYRE_ERUPTION_RANGE);
}
static int PyrebornPrepareWall(PlayState* play,Player* p) {
    Vec3f f=ZephyrDir(p->actor.shape.rot.y),side={f.z,0,-f.x};
    Vec3f center=LuminaryAdd(p->actor.world.pos,f,PYRE_WALL_DISTANCE),point;
    /* Preview and commit share precisely the same seven samples. Reject the
     * entire wall on a blocked edge, door plane, unsafe/wet surface or seam. */
    for(int i=0;i<PYREBORN_WALL_MAX;++i){
        Vec3f sample=LuminaryAdd(center,side,(i-PYREBORN_WALL_MAX/2)*PYRE_WALL_STEP);
        if(!PyrebornPlacePoint(play,p,sample,&point,PYRE_ERUPTION_RANGE))return 0;
        if(i&&!PyrebornClear(play,sPyreborn.wallPreview[i-1],point,8.0f))return 0;
        sPyreborn.wallPreview[i]=point;
    }
    return 1;
}
static void PyrebornAgeFire(void) {
    for(int i=0;i<PYREBORN_CINDER_MAX;++i)sPyreborn.trail[i].life=PyrebornFireAge(sPyreborn.trail[i].life);
    for(int i=0;i<PYREBORN_WALL_MAX;++i)sPyreborn.wall[i].life=PyrebornFireAge(sPyreborn.wall[i].life);
    sPyreborn.eruptionLife=PyrebornFireAge(sPyreborn.eruptionLife);
}
static void PyrebornSampleTrail(PlayState* play,Player* p) {
    if(!sPyreborn.actions.cinderEmit){sPyreborn.trailSampled=0;return;}
    Vec3f pos;
    if(!PyrebornGround(play,p->actor.world.pos,&pos))return;
    if(sPyreborn.trailSampled){
        f32 dist=LuminaryLength(LuminaryDelta(pos,sPyreborn.trailLast));
        if(dist<PYREBORN_CINDER_SPACING)return;
        /* Never interpolate segments over a warp/door/ledge or obstruction. */
        if(dist>40.0f||!PyrebornClear(play,sPyreborn.trailLast,pos,7.0f)){
            sPyreborn.actions.cinderEmit=0;sPyreborn.trailSampled=0;return;
        }
    }
    if(!LuminaryDoorClear(play,pos,pos)){sPyreborn.actions.cinderEmit=0;return;}
    int slot=-1;
    for(int i=0;i<PYREBORN_CINDER_MAX;++i){
        if(!sPyreborn.trail[i].life){slot=i;break;}
        if(slot<0||sPyreborn.trail[i].life<sPyreborn.trail[slot].life)slot=i;
    }
    if(slot>=0){
        sPyreborn.trail[slot]=(PyrebornFire){pos,PYREBORN_CINDER_LIFE};
        sPyreborn.trailLast=pos;sPyreborn.trailSampled=1;
    }
}
static int PyrebornRegisterStrike(PlayState* play,Player* p,Actor* target,int index) {
    PyrebornStrike* s=&sPyreborn.strikes[index];
    if(s->registered||(s->frame==play->gameplayFrames&&s->hit.base.actor))return 0;
    Vec3f center=target->focus.pos;
    if(LuminaryLength(LuminaryDelta(center,target->world.pos))>75.0f)center=target->world.pos;
    if(fabsf(center.x)>32720.0f||fabsf(center.y)>32720.0f||fabsf(center.z)>32720.0f)return 0;
#ifdef HYDRO_HOST_MM
    ColliderCylinderInit init={
        {COL_MATERIAL_NONE,AT_ON|AT_TYPE_PLAYER,AC_NONE,OC1_NONE,OC2_NONE,COLSHAPE_CYLINDER},
        {ELEM_MATERIAL_UNK2,{DMG_FIRE_ARROW,0,2},{0,0,0},ATELEM_ON|ATELEM_SFX_NORMAL,ACELEM_NONE,OCELEM_NONE},
        {22,44,0,{0,0,0}}
    };
    Collider_InitAndSetCylinder(play,&s->hit,&p->actor,&init);
#else
    ColliderCylinderInit init={
        {COLTYPE_NONE,AT_ON|AT_TYPE_PLAYER,AC_NONE,OC1_NONE,OC2_NONE,COLSHAPE_CYLINDER},
        {ELEMTYPE_UNK1,{DMG_MAGIC_FIRE,0,2},{0,0,0},TOUCH_ON,BUMP_NONE,OCELEM_NONE},
        {22,44,0,{0,0,0}}
    };
    Collider_InitCylinder(play,&s->hit);
    Collider_SetCylinder(play,&s->hit,&p->actor,&init);
#endif
    s->hit.dim.pos.x=(s16)center.x;s->hit.dim.pos.y=(s16)(center.y-22.0f);s->hit.dim.pos.z=(s16)center.z;
    s->frame=play->gameplayFrames;s->id=target->id;s->intended=target;
    if(CollisionCheck_SetAT(play,&play->colChkCtx,&s->hit.base)<0){
        s->hit.base.atFlags&=~AT_ON;s->intended=NULL;return 0;
    }
    s->registered=1;return 1;
}
/* Live hostile enemy only; all native fire effects are routed through an
 * exact intended enemy collider. One registration per target per tick even
 * when several ground fires overlap. Native damage and invulnerability win. */
static int PyrebornEnemyNear(PlayState* play,Actor* target,Vec3f center,f32 range,f32 height) {
    Vec3f d=LuminaryDelta(target->world.pos,center);
    if(fabsf(d.y)>height)return 0;
    d.y=0;
    if(LuminaryLength(d)>range)return 0;
    return PyrebornClear(play,center,target->world.pos,10.0f);
}
static void PyrebornDamage(PlayState* play,Player* p,int lash,int eruption,int pulse) {
    if(!lash&&!eruption&&!pulse)return;
    int struck=0,scanned=0;
    f32 height=Player_GetHeight(p);
    Vec3f forward=ZephyrDir(sPyreborn.lashYaw);
    for(Actor* a=ZephyrFirstEnemy(play);a&&struck<PYRE_STRIKES&&scanned++<PYRE_SCAN_LIMIT;a=a->next){
        if(!PyrebornEnemy(play,a))continue;
        int hit=0;
        if(lash){
            Vec3f d=LuminaryDelta(a->world.pos,sPyreborn.lashOrigin);d.y=0;
            Vec3f dir=LuminaryNormalize(d,forward);
            hit=dir.x*forward.x+dir.z*forward.z>=0.10f&&
                PyrebornEnemyNear(play,a,sPyreborn.lashOrigin,92.0f,height*.88f);
        }
        if(!hit&&eruption)hit=PyrebornEnemyNear(play,a,sPyreborn.eruption,53.0f,height*1.35f);
        if(!hit&&pulse){
            for(int i=0;i<PYREBORN_CINDER_MAX&&!hit;++i)
                if(sPyreborn.trail[i].life)hit=PyrebornEnemyNear(play,a,sPyreborn.trail[i].pos,PYRE_TRAIL_RADIUS,height*.6f);
            for(int i=0;i<PYREBORN_WALL_MAX&&!hit;++i)
                if(sPyreborn.wall[i].life)hit=PyrebornEnemyNear(play,a,sPyreborn.wall[i].pos,PYRE_WALL_RADIUS,height*1.2f);
        }
        if(hit&&PyrebornRegisterStrike(play,p,a,struck))++struck;
    }
}
/* One shared crackling ember bed at the actual closest burning point.
 * This keeps spatial cues aligned with ground fires while capping channels
 * even with a full trail and firewall. Ground previews never emit the bed.
 * A separate low-volume native fire-charge loop stops before release. */
static void PyrebornUpdateAudio(PlayState* play,Player* p) {
    int charging=(sPyreborn.actions.phase==PYREBORN_B_PENDING&&sPyreborn.actions.ticks>=PYREBORN_CHARGE_START&&
                  sPyreborn.eruptionPreviewValid)||
                 (sPyreborn.actions.phase==PYREBORN_R_PENDING&&sPyreborn.actions.ticks>=PYREBORN_R_HOLD&&
                  sPyreborn.wallValid);
    if(charging){
        Vec3f hand=p->actor.world.pos;hand.y+=Player_GetHeight(p)*.58f;
        MedallionLoop_Update(play,&sPyreborn.chargeSound,&hand,NA_SE_PL_ARROW_CHARGE_FIRE,.40f);
    }else MedallionLoop_Stop(&sPyreborn.chargeSound);
    Vec3f closest={0,0,0};f32 nearest=1.0e30f,volume=0;
    const PyrebornFire* pools[]={sPyreborn.trail,sPyreborn.wall};
    const int counts[]={PYREBORN_CINDER_MAX,PYREBORN_WALL_MAX};
    for(int pool=0;pool<2;++pool)for(int i=0;i<counts[pool];++i){
        const PyrebornFire* node=&pools[pool][i];
        if(!node->life)continue;
        Vec3f delta=LuminaryDelta(node->pos,p->actor.world.pos);
        f32 distance=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;
        if(distance>=nearest)continue;
        closest=node->pos;nearest=distance;
        volume=(pool?.40f:.30f)*LuminarySmooth(node->life/12.0f);
    }
    if(sPyreborn.eruptionLife){
        Vec3f delta=LuminaryDelta(sPyreborn.eruption,p->actor.world.pos);
        f32 distance=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;
        if(distance<nearest){
            closest=sPyreborn.eruption;
            volume=.42f*LuminarySmooth(sPyreborn.eruptionLife/12.0f);
        }
    }
    if(volume>0.001f)MedallionLoop_Update(play,&sPyreborn.fireSound,&closest,NA_SE_EV_TORCH,volume);
    else MedallionLoop_Stop(&sPyreborn.fireSound);
}
static void PyrebornFilter(Input* pad,u32 mask) {
    sPyreborn.filtered=1;sPyreborn.filteredMask=mask;
    sPyreborn.savedCur=pad->cur.button;sPyreborn.savedPress=pad->press.button;sPyreborn.savedRel=pad->rel.button;
    pad->cur.button&=~mask;pad->press.button&=~mask;pad->rel.button&=~mask;
}
static void PyrebornBeginInput(PlayState* play,Player* p) {
    if(p!=GET_PLAYER(play)||sPyreborn.owner!=p)return;
    if(!PyrebornActive(p)||!PyrebornRoomReady(play)||(p->stateFlags1&PLAYER_STATE1_DEAD)){
        PyrebornReset(p);return;
    }
    Input* pad=&play->state.input[0];
    int allowed=HydroControls(play,p)&&Player_BanjoHasGameplayInput(play,p);
    sPyreborn.firstPerson=HydroFirstPerson(play);
    u32 exitButton=0;
    if(allowed&&!(pad->cur.button&BTN_L)){
#ifdef HYDRO_HOST_MM
        for(int i=1;i<4;++i)if((pad->press.button&sPlayerItemButtons[i])&&
            Player_GetItemOnButton(play,p,(EquipSlot)i)==ITEM_MEDALLION_FIRE)exitButton|=sPlayerItemButtons[i];
        if(CVarGetInteger("gEnhancements.Dpad.DpadEquips",0))
            for(int i=0;i<4;++i)if((pad->press.button&sDpadItemButtons[i])&&
                Player_Dpad_GetItemOnButton(play,p,(DpadEquipSlot)i)==ITEM_MEDALLION_FIRE)exitButton|=sDpadItemButtons[i];
#else
        const u16 buttons[]={BTN_B,BTN_CLEFT,BTN_CDOWN,BTN_CRIGHT,BTN_DUP,BTN_DDOWN,BTN_DLEFT,BTN_DRIGHT};
        for(int i=1;i<8;++i)if((pad->press.button&buttons[i])&&Player_GetItemOnButton(play,i)==ITEM_MEDALLION_FIRE)
            exitButton|=buttons[i];
#endif
    }
    if(exitButton){Player_PlaySfx(p,NA_SE_EV_BURN_OUT);PyrebornReset(p);PyrebornFilter(pad,exitButton|BTN_B|BTN_R);return;}
    int interrupted=play->state.frames-sPyreborn.lastFrame>1||LuminaryHealth()<sPyreborn.health||
                    (p->cylinder.base.acFlags&AC_HIT);
    sPyreborn.lastFrame=play->state.frames;sPyreborn.health=LuminaryHealth();
    sPyreborn.canAct=allowed&&!interrupted&&!(pad->cur.button&BTN_L)&&PyrebornCanAct(play,p);
    PyrebornStopStrikes();
    PyrebornAgeFire();
    PyrebornActions before=sPyreborn.actions;
    unsigned event=PyrebornActions_Tick(&sPyreborn.actions,sPyreborn.canAct,
        !!(pad->cur.button&BTN_B),!!(pad->press.button&BTN_B),!!(pad->rel.button&BTN_B),
        !!(pad->cur.button&BTN_R),!!(pad->press.button&BTN_R),!!(pad->rel.button&BTN_R));
    if(!sPyreborn.canAct){PyrebornCancel();return;}
    if(before.phase!=sPyreborn.actions.phase){
        sPyreborn.previousCharge=before.phase==PYREBORN_B_PENDING&&sPyreborn.actions.phase==PYREBORN_LASH?before.ticks:0;
        sPyreborn.previousWallAim=before.phase==PYREBORN_R_PENDING&&sPyreborn.actions.phase==PYREBORN_FIREWALL?before.ticks:0;
    }
    if(event==PYREBORN_LASH_START){
        sPyreborn.lashOrigin=p->actor.world.pos;sPyreborn.lashYaw=p->actor.shape.rot.y;
        Player_PlaySfx(p,NA_SE_EV_FLAME_IGNITION);
    }
    if(event==PYREBORN_LASH_STRIKE)Player_PlaySfx(p,NA_SE_IT_LASH);
    if(sPyreborn.actions.phase==PYREBORN_B_PENDING&&sPyreborn.actions.ticks>=PYREBORN_CHARGE_START)
        sPyreborn.eruptionPreviewValid=PyrebornPrepareEruption(play,p,&sPyreborn.eruptionPreview);
    else sPyreborn.eruptionPreviewValid=0;
    if(event==PYREBORN_ERUPTION_START){
        sPyreborn.eruptionValid=PyrebornPrepareEruption(play,p,&sPyreborn.eruption);
        if(!sPyreborn.eruptionValid){sPyreborn.actions.phase=PYREBORN_IDLE;LuminaryError();}
        else Player_PlaySfx(p,NA_SE_EV_FLAME_IGNITION);
    }
    int eruption=event==PYREBORN_ERUPTION_STRIKE&&sPyreborn.eruptionValid;
    if(eruption){
        /* Never silently retarget another actor or ground. Revalidate the
         * cast's exact original spot immediately before the single damage hit. */
        Vec3f spot=sPyreborn.eruption;
        if(!PyrebornPlacePoint(play,p,spot,&sPyreborn.eruption,PYRE_ERUPTION_RANGE)){
            sPyreborn.eruptionValid=0;eruption=0;LuminaryError();
        }else{
            sPyreborn.eruptionLife=23;
            SoundSource_PlaySfxAtFixedWorldPos(play,&sPyreborn.eruption,23,NA_SE_IT_EXPLOSION_FRAME);
        }
    }
    if(sPyreborn.actions.phase==PYREBORN_R_PENDING&&sPyreborn.actions.ticks>=PYREBORN_R_HOLD)
        sPyreborn.wallValid=PyrebornPrepareWall(play,p);
    else if(event!=PYREBORN_WALL_START&&sPyreborn.actions.phase!=PYREBORN_FIREWALL)sPyreborn.wallValid=0;
    if(event==PYREBORN_WALL_START){
        /* Retain the most recently displayed valid line, then verify it at the release beat. */
        if(!sPyreborn.wallValid){sPyreborn.actions.phase=PYREBORN_IDLE;LuminaryError();}
        else Player_PlaySfx(p,NA_SE_PL_MAGIC_FIRE);
    }
    if(event==PYREBORN_WALL_PLACE&&sPyreborn.wallValid){
        Vec3f verified[PYREBORN_WALL_MAX];int valid=1;
        /* Commit the shown line, not a freshly scaled or pivoted location. */
        for(int i=0;i<PYREBORN_WALL_MAX;++i)
            if(!PyrebornPlacePoint(play,p,sPyreborn.wallPreview[i],&verified[i],PYRE_ERUPTION_RANGE)||
                (i&&!PyrebornClear(play,verified[i-1],verified[i],8.0f))){valid=0;break;}
        if(valid){
            for(int i=0;i<PYREBORN_WALL_MAX;++i)sPyreborn.wall[i]=(PyrebornFire){verified[i],PYREBORN_FIREWALL_LIFE};
            SoundSource_PlaySfxAtFixedWorldPos(play,&verified[PYREBORN_WALL_MAX/2],35,NA_SE_EV_FIRE_PILLAR);
        }else LuminaryError();
        sPyreborn.wallValid=0;
    }
    if(event==PYREBORN_CINDER_START){sPyreborn.trailSampled=0;Player_PlaySfx(p,NA_SE_EV_FIRE_PILLAR_S);}
    PyrebornSampleTrail(play,p);
    PyrebornUpdateAudio(play,p);
    int pulse=0;
    if(PyrebornFirePulse(play->gameplayFrames)){
        for(int i=0;i<PYREBORN_CINDER_MAX&&!pulse;++i)pulse=sPyreborn.trail[i].life>0;
        for(int i=0;i<PYREBORN_WALL_MAX&&!pulse;++i)pulse=sPyreborn.wall[i].life>0;
    }
    PyrebornDamage(play,p,event==PYREBORN_LASH_STRIKE,eruption,pulse);
    PyrebornFilter(pad,BTN_B|BTN_R);
}
static void PyrebornEndInput(PlayState* play,Player* p) {
    if(!sPyreborn.filtered||p!=GET_PLAYER(play))return;
    Input* pad=&play->state.input[0];
    pad->cur.button=(pad->cur.button&~sPyreborn.filteredMask)|(sPyreborn.savedCur&sPyreborn.filteredMask);
    pad->press.button=(pad->press.button&~sPyreborn.filteredMask)|(sPyreborn.savedPress&sPyreborn.filteredMask);
    pad->rel.button=(pad->rel.button&~sPyreborn.filteredMask)|(sPyreborn.savedRel&sPyreborn.filteredMask);
    sPyreborn.filtered=0;
}
static void PyrebornBeforeMove(PlayState* play,Player* p) {
    if(!PyrebornLiveOwner(play)||p!=sPyreborn.owner)return;
    PyrebornActions* a=&sPyreborn.actions;
    int stationary=a->phase==PYREBORN_ACTIVATE||a->phase==PYREBORN_LASH||a->phase==PYREBORN_ERUPTION||
        a->phase==PYREBORN_FIREWALL||(a->phase==PYREBORN_B_PENDING&&a->ticks>=PYREBORN_CHARGE_START)||
        (a->phase==PYREBORN_R_PENDING&&a->ticks>=PYREBORN_R_HOLD);
    if(!stationary)return;
#ifdef HYDRO_HOST_MM
    p->actor.speed=0.0f;
#else
    p->actor.speedXZ=0.0f;
#endif
}
static s16 PyrebornBlendAngle(s16 a,s16 b,f32 w) {return (s16)(a+(s32)((s16)(b-a)*w));}
static const Vec3s* PyrebornPose(const PyrebornActions* a,f32* weight) {
    int n=a->ticks;
    *weight=1.0f;
#define PYRE_FRAME(name) sPyreborn##name##Frames[n<(int)(sizeof(sPyreborn##name##Frames)/sizeof(sPyreborn##name##Frames[0]))?n:(int)(sizeof(sPyreborn##name##Frames)/sizeof(sPyreborn##name##Frames[0]))-1]
    switch(a->phase){
        case PYREBORN_ACTIVATE:
            *weight=LuminarySmooth(n/4.0f)*LuminarySmooth((PYREBORN_ACTIVATE_TICKS-n)/5.0f);return PYRE_FRAME(Activate);
        case PYREBORN_B_PENDING:
            if(n<PYREBORN_CHARGE_START)return NULL;
            n-=PYREBORN_CHARGE_START;*weight=LuminarySmooth((n+1)/5.0f);return PYRE_FRAME(Gather);
        case PYREBORN_LASH:
            *weight=LuminarySmooth((n+1)/4.0f)*LuminarySmooth((PYREBORN_LASH_TICKS-n)/5.0f);return PYRE_FRAME(Lash);
        case PYREBORN_ERUPTION:
            *weight=LuminarySmooth((PYREBORN_ERUPTION_TICKS-n)/4.0f);return PYRE_FRAME(Eruption);
        case PYREBORN_R_PENDING:
            if(n<PYREBORN_R_HOLD)return NULL;
            n-=PYREBORN_R_HOLD;*weight=LuminarySmooth((n+1)/4.0f);return PYRE_FRAME(WallAim);
        case PYREBORN_FIREWALL:
            *weight=LuminarySmooth((PYREBORN_WALL_TICKS-n)/5.0f);return PYRE_FRAME(WallCast);
        default:
            /* While leaving Cinderwake, native run/idle remains in charge.
             * The short ignition pose blends only the upper body; no leg
             * overrides during native movement. */
            if(a->cinderEmit>PYREBORN_CINDER_EMIT-10){
                n=PYREBORN_CINDER_EMIT-a->cinderEmit;
                *weight=.65f*LuminarySmooth((n+1)/3.0f)*LuminarySmooth((10-n)/4.0f);
                return PYRE_FRAME(Cinder);
            }
            return NULL;
    }
#undef PYRE_FRAME
}
void Pyreborn_PoseLimb(Player* p,int limb,Vec3s* rot) {
    if(!PyrebornActive(p)||!sPyreborn.canAct||sPyreborn.firstPerson)return;
    f32 w;const Vec3s* pose=PyrebornPose(&sPyreborn.actions,&w);
    if(!pose)return;
    if(sPyreborn.actions.phase==PYREBORN_IDLE&&limb<14)return;
    for(int i=0;i<(int)sizeof(sPyrebornPoseLimbs);++i)if(limb==sPyrebornPoseLimbs[i]){
        Vec3s target=pose[i];
        if(sPyreborn.actions.phase==PYREBORN_LASH&&sPyreborn.actions.ticks<4&&sPyreborn.previousCharge>=PYREBORN_CHARGE_START){
            PyrebornActions old=sPyreborn.actions;old.phase=PYREBORN_B_PENDING;old.ticks=sPyreborn.previousCharge;
            f32 ow;const Vec3s* prior=PyrebornPose(&old,&ow);
            if(prior){f32 t=LuminarySmooth(sPyreborn.actions.ticks/4.0f);
                target.x=PyrebornBlendAngle(prior[i].x,target.x,t);
                target.y=PyrebornBlendAngle(prior[i].y,target.y,t);
                target.z=PyrebornBlendAngle(prior[i].z,target.z,t);w=ow+(w-ow)*t;}
        }
        if(sPyreborn.actions.phase==PYREBORN_FIREWALL&&sPyreborn.actions.ticks<4&&sPyreborn.previousWallAim>=PYREBORN_R_HOLD){
            PyrebornActions old=sPyreborn.actions;old.phase=PYREBORN_R_PENDING;old.ticks=sPyreborn.previousWallAim;
            f32 ow;const Vec3s* prior=PyrebornPose(&old,&ow);
            if(prior){f32 t=LuminarySmooth(sPyreborn.actions.ticks/4.0f);
                target.x=PyrebornBlendAngle(prior[i].x,target.x,t);
                target.y=PyrebornBlendAngle(prior[i].y,target.y,t);
                target.z=PyrebornBlendAngle(prior[i].z,target.z,t);w=ow+(w-ow)*t;}
        }
        rot->x=PyrebornBlendAngle(rot->x,target.x,w);
        rot->y=PyrebornBlendAngle(rot->y,target.y,w);
        rot->z=PyrebornBlendAngle(rot->z,target.z,w);return;
    }
}

/* Optimized R3 volumetric bake: one 32x32 RGBA32 texture upload per draw,
 * bounded billboard vertices, independent uneven lobe sizes and fading
 * age. No raymarch in the game renderer and no simulation from the draw. */
#define PYRE_DRAW_MAX 78
typedef struct {Vec3f p;f32 h,w;u8 alpha;} PyrebornLobe;
static const u8 sPyrebornDrawKey=0;
static void PyrebornAddLobe(PyrebornLobe* list,int* count,Vec3f p,f32 h,f32 w,u8 alpha) {
    if(*count>=PYRE_DRAW_MAX||h<0.5f||w<0.5f||!alpha)return;
    list[(*count)++]=(PyrebornLobe){p,h,w,alpha};
}
static void PyrebornGroundLobes(PyrebornLobe* list,int* count,Vec3f base,f32 h,f32 w,u8 alpha,s16 angle) {
    /* One wider bright root and a short offset turbulent crown. */
    PyrebornAddLobe(list,count,base,h*(.84f+.14f*Math_SinS(angle)),w,alpha);
    Vec3f p={base.x+w*.42f*Math_SinS(angle),base.y,base.z+w*.42f*Math_CosS(angle)};
    PyrebornAddLobe(list,count,p,h*(.54f+.15f*Math_CosS(angle)),w*.76f,(u8)(alpha*.86f));
}
static void PyrebornDrawLobes(PlayState* play,Gfx** dl,PyrebornLobe* list,int count,Vec3f origin) {
    if(!count)return;
    Vtx* v=LuminaryAllocVtx(play->state.gfxCtx,count*4);
    if(!v)return;
    Vec3f cam=Play_GetCamera(play,CAM_ID_MAIN)->eye;
    /* Far-to-near for overlapping translucent flame sheets; count bounded. */
    f32 depths[PYRE_DRAW_MAX];
    for(int i=0;i<count;++i){
        Vec3f d=LuminaryDelta(list[i].p,cam);
        depths[i]=d.x*d.x+d.y*d.y+d.z*d.z;
    }
    for(int i=1;i<count;++i){
        PyrebornLobe l=list[i];f32 d=depths[i];
        int j=i;
        while(j>0&&depths[j-1]<d){list[j]=list[j-1];depths[j]=depths[j-1];--j;}
        list[j]=l;depths[j]=d;
    }
    for(int i=0;i<count;++i){
        PyrebornLobe* l=&list[i];Vec3f view=LuminaryDelta(cam,l->p);
        Vec3f side=LuminaryNormalize((Vec3f){view.z,0,-view.x},(Vec3f){1,0,0});
        for(int j=0;j<4;++j){
            int right=j==1||j==2,top=j>=2;
            Vec3f q=LuminaryDelta(LuminaryAdd(l->p,side,(right?1.0f:-1.0f)*l->w),origin);
            q.y+=top?l->h:0;
            if(fabsf(q.x)>32760.0f||fabsf(q.y)>32760.0f||fabsf(q.z)>32760.0f)return;
            v[i*4+j]=(Vtx)VTX((s16)q.x,(s16)q.y,(s16)q.z,right?31*32:0,top?0:31*32,255,255,255,l->alpha);
        }
    }
    gDPPipeSync((*dl)++);
    gDPSetTextureLUT((*dl)++,G_TT_NONE);
    gDPSetTextureFilter((*dl)++,G_TF_BILERP);
    gDPLoadTextureBlock((*dl)++,sPyrebornFlameFrames[(play->gameplayFrames>>1)&7],G_IM_FMT_RGBA,G_IM_SIZ_32b,
        32,32,0,G_TX_CLAMP,G_TX_CLAMP,5,5,G_TX_NOLOD,G_TX_NOLOD);
    gSPTexture((*dl)++,0xFFFF,0xFFFF,0,G_TX_RENDERTILE,G_ON);
    gDPSetCombineMode((*dl)++,G_CC_MODULATEIA,G_CC_MODULATEIA);
    FrameInterpolation_RecordOpenChild(&sPyrebornDrawKey,0);
    Matrix_Translate(origin.x,origin.y,origin.z,MTXMODE_NEW);
    if(LuminaryMatrix(play,dl)){
        for(int i=0;i<count;i+=8){
            int n=count-i<8?count-i:8;
            gSPVertex((*dl)++,(uintptr_t)&v[i*4],n*4,0);
            for(int j=0;j<n;++j){
                int k=j*4;gSP2Triangles((*dl)++,k,k+1,k+2,0,k,k+2,k+3,0);
            }
        }
        gSPPopMatrix((*dl)++,G_MTX_MODELVIEW);
    }
    FrameInterpolation_RecordCloseChild();
}
static Vec3f PyrebornHand(Player* p,int right) {
    return NightstalkerHand(p,right);
}
static void PyrebornDraw(PlayState* play,Player* p,int localBody) {
    if(!localBody||p!=GET_PLAYER(play)||!PyrebornActive(p)||!PyrebornRoomReady(play)||
       sPyreborn.firstPerson||p->actor.scale.y<=0.0f)return;
    GraphicsContext* gfxCtx=play->state.gfxCtx;
    uintptr_t head=(uintptr_t)gfxCtx->polyXlu.p,tail=(uintptr_t)gfxCtx->polyXlu.d;
    if(!head||tail<head||tail-head<32768)return;
    PyrebornActions* a=&sPyreborn.actions;
    Vec3f base=p->actor.world.pos;
    f32 h=Player_GetHeight(p);s16 phase=(s16)(play->gameplayFrames*0xA80u);
    PyrebornLobe lobes[PYRE_DRAW_MAX];int n=0;
    /* Prioritize persistent world-space damage regions before embellishment. */
    for(int i=0;i<PYREBORN_CINDER_MAX;++i)if(sPyreborn.trail[i].life){
        f32 w=LuminarySmooth(sPyreborn.trail[i].life/12.0f);
        PyrebornGroundLobes(lobes,&n,sPyreborn.trail[i].pos,17.0f+8.0f*Math_SinS((s16)(i*0x39A7)),11.0f,(u8)(220*w),phase+i*0x39A7);
    }
    for(int i=0;i<PYREBORN_WALL_MAX;++i)if(sPyreborn.wall[i].life){
        f32 w=LuminarySmooth(sPyreborn.wall[i].life/15.0f);
        PyrebornGroundLobes(lobes,&n,sPyreborn.wall[i].pos,h*(.68f+.26f*Math_SinS((s16)(i*0x3571))),16.0f,(u8)(240*w),phase+i*0x3571);
    }
    if(sPyreborn.eruptionLife){
        f32 t=1.0f-sPyreborn.eruptionLife/23.0f,rise=LuminarySmooth((t+.10f)*4.0f),fade=LuminarySmooth((1-t)*4.0f);
        Vec3f p0=sPyreborn.eruption;u8 opacity=(u8)(245*fade);
        PyrebornAddLobe(lobes,&n,p0,h*1.8f*rise,20.0f,opacity);
        for(int j=0;j<5;++j){
            s16 th=(s16)(j*0x3333+phase/8);Vec3f q={p0.x+17*Math_SinS(th),p0.y,p0.z+17*Math_CosS(th)};
            PyrebornAddLobe(lobes,&n,q,h*(.68f+.27f*Math_SinS((s16)(j*0x4222+phase)))*rise,14.0f,(u8)(opacity*.87f));
        }
    }
    /* Firewall placement preview: low translucent gold/orange embers in the
     * exact seven-node line. No damage until the release cast commits. */
    if(sPyreborn.wallValid&&a->phase==PYREBORN_R_PENDING&&a->ticks>=PYREBORN_R_HOLD)
        for(int i=0;i<PYREBORN_WALL_MAX;++i)PyrebornAddLobe(lobes,&n,sPyreborn.wallPreview[i],5.0f,11.0f,105);
    if(a->phase==PYREBORN_ACTIVATE){
        f32 t=a->ticks/(f32)PYREBORN_ACTIVATE_TICKS;
        u8 opacity=(u8)(210*LuminarySmooth(t*4.0f)*LuminarySmooth((1-t)*4.0f));
        for(int i=0;i<5;++i){
            s16 th=phase+i*0x3333;Vec3f q={base.x+h*.28f*Math_SinS(th),base.y,base.z+h*.28f*Math_CosS(th)};
            PyrebornAddLobe(lobes,&n,q,h*(.65f+.22f*Math_CosS(th)),h*.19f,opacity);
        }
    }
    if(a->phase==PYREBORN_LASH&&a->ticks>=5&&a->ticks<29){
        f32 u=(a->ticks-5)/24.0f,w=LuminarySmooth(u*6.0f)*LuminarySmooth((1-u)*4.0f);
        /* Arc follows the authored right-arm sweep before expanding from the
         * cast origin. Vary short lobe heights rather than using a tendril. */
        for(int i=0;i<7;++i){
            f32 along=i/6.0f;s16 th=(s16)(sPyreborn.lashYaw+(s16)(0x3600-(u+.38f*along)*0x7200));
            f32 r=24.0f+52.0f*u+9.0f*along;
            Vec3f q=LuminaryAdd(sPyreborn.lashOrigin,ZephyrDir(th),r);q.y+=h*(.40f+.12f*along);
            if(PyrebornClear(play,sPyreborn.lashOrigin,q,4.0f))
                PyrebornAddLobe(lobes,&n,q,13.0f+7.0f*Math_SinS((s16)(phase+i*0x737)),14.0f,(u8)(225*w));
        }
    }
    if(sPyreborn.eruptionPreviewValid&&a->phase==PYREBORN_B_PENDING){
        Vec3f q=sPyreborn.eruptionPreview;
        PyrebornAddLobe(lobes,&n,q,5.0f,19.0f,115);
    }
    if(a->phase==PYREBORN_B_PENDING&&a->ticks>=PYREBORN_CHARGE_START){
        Vec3f hand=PyrebornHand(p,1);hand.y+=2.5f;
        f32 w=LuminarySmooth((a->ticks-PYREBORN_CHARGE_START+1)/12.0f);
        PyrebornAddLobe(lobes,&n,hand,12.0f+6.0f*w,9.0f,(u8)(240*w));
    }
    if(PyrebornBodyReady(p))for(int i=0;i<2;++i){
        Vec3f hand=PyrebornHand(p,i);hand.y+=2.0f;
        PyrebornAddLobe(lobes,&n,hand,7.0f+2.5f*Math_SinS((s16)(phase+i*0x7000)),4.5f,155);
    }
    OPEN_DISPS(gfxCtx);
#ifdef HYDRO_HOST_MM
    Gfx_SetupDL25_Xlu(gfxCtx);
#else
    Gfx_SetupDL_25Xlu(gfxCtx);
#endif
    gDPPipeSync(POLY_XLU_DISP++);
    gDPSetCycleType(POLY_XLU_DISP++,G_CYC_1CYCLE);
    gDPSetRenderMode(POLY_XLU_DISP++,G_RM_ZB_XLU_SURF,G_RM_ZB_XLU_SURF2);
    gDPSetAlphaCompare(POLY_XLU_DISP++,G_AC_NONE);
    gSPClearGeometryMode(POLY_XLU_DISP++,G_LIGHTING|G_CULL_BOTH|G_FOG|G_TEXTURE_GEN|G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(POLY_XLU_DISP++,G_ZBUFFER|G_SHADE|G_SHADING_SMOOTH);
    Matrix_Push();
    /* Use fixed room-local origin, not interpolated player translation, so
     * Cinderwake/Firewall remain anchored between simulation frames. */
    PyrebornDrawLobes(play,&POLY_XLU_DISP,lobes,n,sPyreborn.drawOrigin);
    Matrix_Pop();
#ifdef HYDRO_HOST_MM
    Gfx_SetupDL25_Xlu(gfxCtx);
#else
    Gfx_SetupDL_25Xlu(gfxCtx);
#endif
    CLOSE_DISPS(gfxCtx);
}
#undef PYRE_DRAW_MAX
#undef PYRE_STRIKES
#undef PYRE_SCAN_LIMIT
#undef PYRE_ERUPTION_RANGE
#undef PYRE_WALL_DISTANCE
#undef PYRE_WALL_STEP
#undef PYRE_TRAIL_RADIUS
#undef PYRE_WALL_RADIUS
