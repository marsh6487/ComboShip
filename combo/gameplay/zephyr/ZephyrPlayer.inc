/* Private native player TU, after Soulweaver. Zephyr alters only normal
 * free-motion integration. No actor spawns, warps, switch writes or save state. */
#include "combo/gameplay/zephyr/ZephyrActions.h"
#ifndef HYDRO_HOST_MM
extern int Randomizer_SoulCanDamageActor(PlayState*,Actor*);
#endif
#define ZEPHYR_STRIKES 6
#define ZEPHYR_SCAN_LIMIT 64
typedef struct {
    ColliderCylinder hit;
    Actor* intended;
    s16 id;
    u32 frame;
    u8 registered;
} ZephyrStrike;
static struct {
    PlayState* play;
    Player* owner;
    ZephyrActions actions;
    MedallionLoop glideSound,vortexSound;
    ZephyrStrike strikes[ZEPHYR_STRIKES];
    Vec3f vortex;
    s16 dashYaw,stickYaw;
    f32 stickMagnitude;
    s32 room,health;
    u32 lastFrame,filteredMask,savedCur,savedPress,savedRel;
    u8 active,firstPerson,filtered,flightAllowed,launchTicks,landTicks,wasAerial,vortexValid,poseWeight,glideHeld,riseBlendTicks;
} sZephyr;

static int ZephyrOwned(void) {
#ifdef HYDRO_HOST_MM
    return (Nei_Save()->ootQuestItems&(1u<<OOT_QUEST_MEDALLION_FOREST))!=0;
#else
    return CHECK_QUEST_ITEM(QUEST_MEDALLION_FOREST)!=0;
#endif
}
static int ZephyrActive(Player* p) {
    return sZephyr.active&&sZephyr.owner==p&&HydroEnabled()&&ZephyrOwned()&&HydroHuman(p);
}
static int ZephyrBodyReady(Player* p) {
    return ZephyrActive(p)&&!sZephyr.firstPerson&&(sZephyr.actions.phase!=ZEPHYR_ACTIVATE||
                            sZephyr.actions.ticks>=ZEPHYR_ACTIVATE_TICKS/2);
}
static int ZephyrRoomReady(PlayState* play) {
    return play==sZephyr.play&&play->roomCtx.curRoom.num>=0&&
        play->roomCtx.curRoom.num==sZephyr.room&&!play->roomCtx.status&&play->roomCtx.prevRoom.num<0&&
        play->transitionTrigger==TRANS_TRIGGER_OFF&&play->transitionMode==TRANS_MODE_OFF;
}
static void ZephyrStopStrikes(void) {
    for(int i=0;i<ZEPHYR_STRIKES;++i){
        /* The native AT list can still hold this address. Disable, don't free
         * or clear the cylinder until a later native simulation frame. */
        sZephyr.strikes[i].hit.base.atFlags&=~AT_ON;
        sZephyr.strikes[i].registered=0;
        sZephyr.strikes[i].intended=NULL;
    }
}
static void ZephyrReset(Player* p) {
    if(sZephyr.owner!=p)return;
    ZephyrStopStrikes();
    MedallionLoop_Stop(&sZephyr.glideSound);
    MedallionLoop_Stop(&sZephyr.vortexSound);
    sZephyr.active=sZephyr.flightAllowed=sZephyr.vortexValid=sZephyr.poseWeight=0;
    sZephyr.owner=NULL;sZephyr.play=NULL;
    ZephyrActions_Cancel(&sZephyr.actions);
}
static int ZephyrUseItem(PlayState* play,Player* p,s32 item) {
    if(p!=GET_PLAYER(play)||!HydroEnabled()||(play->state.input[0].cur.button&BTN_L))return 0;
    if(item!=ITEM_MEDALLION_FOREST){
        if (sMedallionExplicitItemUse && item != ITEM_NONE && ZephyrActive(p))
            ZephyrReset(p);
        return 0;
    }
    if(ZephyrActive(p)){Player_PlaySfx(p,NA_SE_PL_MAGIC_WIND_VANISH);ZephyrReset(p);return 1;}
    if(!ZephyrOwned()||!HydroControls(play,p)||!Player_BanjoHasGameplayInput(play,p)||HydroFirstPerson(play)||
       play->roomCtx.curRoom.num<0||play->roomCtx.status||play->roomCtx.prevRoom.num>=0||
       !ItemMagic_HasEnough(play,ZEPHYR_ENTRY_COST)){
        LuminaryError();return 1;
    }
    PyrebornReset(p);
    HydroReset(p);LuminaryReset(p);SoulweaverReset(p);
    ItemMagic_Consume(play,ZEPHYR_ENTRY_COST);
    sZephyr.play=play;sZephyr.owner=p;sZephyr.active=1;
    sZephyr.room=play->roomCtx.curRoom.num;
    sZephyr.lastFrame=play->state.frames;sZephyr.health=LuminaryHealth();
    sZephyr.firstPerson=sZephyr.flightAllowed=sZephyr.launchTicks=sZephyr.landTicks=0;
    sZephyr.vortexValid=sZephyr.wasAerial=sZephyr.poseWeight=sZephyr.riseBlendTicks=0;
    ZephyrActions_Enter(&sZephyr.actions,!!(p->actor.bgCheckFlags&BGCHECKFLAG_GROUND));
    Player_PlaySfx(p,NA_SE_PL_MAGIC_WIND_NORMAL);
    Player_UseItem(play,p,ITEM_NONE);
    return 1;
}
static int ZephyrEnemy(PlayState* play,Actor* actor) {
    if(!actor)return 0;
    int soulMissing=0;
#ifndef HYDRO_HOST_MM
    soulMissing=!Randomizer_SoulCanDamageActor(play,actor);
#endif
    /* MM's existing enemy-soul update gate removes ATTENTION_ENABLED.
     * Do not add a new randomizer check or alter ownership. */
    return ZephyrEnemyAllowed(actor->room==play->roomCtx.curRoom.num,actor->update!=NULL,
        actor->category==ACTORCAT_ENEMY,!!(actor->flags&ACTOR_FLAG_HOSTILE),
        !!(actor->flags&ACTOR_FLAG_ATTENTION_ENABLED),
        actor->parent||actor->child||(actor->flags&(ACTOR_FLAG_FRIENDLY|ACTOR_FLAG_TALK_OFFER_AUTO_ACCEPTED|
        ACTOR_FLAG_TALK_WITH_C_UP|ACTOR_FLAG_HOOKSHOT_ATTACHED)),
        actor->colChkInfo.mass!=MASS_HEAVY&&actor->colChkInfo.mass!=MASS_IMMOVABLE,
        actor->colChkInfo.health>0,soulMissing);
}
/* Called ONLY inside native AT/AC dispatch. Match exact collider addresses;
 * all unrelated attacks (including SW97, actors and other forms) are unchanged.
 * No stored actor pointer is dereferenced: only the native live AC actor. */
int Zephyr_CollisionTargetAllowed(PlayState* play,Collider* at,Actor* target) {
    for(int i=0;i<ZEPHYR_STRIKES;++i){
        ZephyrStrike* s=&sZephyr.strikes[i];
        if(at!=&s->hit.base)continue;
        int owner=sZephyr.owner&&sZephyr.owner==GET_PLAYER(play)&&ZephyrActive(sZephyr.owner)&&
            HydroControls(play,sZephyr.owner)&&Player_BanjoHasGameplayInput(play,sZephyr.owner)&&!HydroFirstPerson(play);
        /* Both native hosts run AT before Actor_UpdateAll; the single valid
         * dispatch is the NEXT gameplay tick, never the registration tick. */
        return ZephyrStrikeTargetAllowed(s->registered,ZephyrStrikeFrameAllowed(s->frame,play->gameplayFrames),
            ZephyrRoomReady(play),owner,target&&target==s->intended&&target->id==s->id,
            target&&ZephyrEnemy(play,target));
    }
    return 1;
}
static Vec3f ZephyrDir(s16 yaw) {
    return (Vec3f){Math_SinS(yaw),0,Math_CosS(yaw)};
}
static int ZephyrDryFloor(PlayState* play,Vec3f pos,f32 maxDiff) {
    f32 waterY=pos.y;WaterBox* water;
    if(WaterBox_GetSurface1(play,&play->colCtx,pos.x,pos.z,&waterY,&water)&&waterY>=pos.y-3.0f)return 0;
    Vec3f probe=pos;probe.y+=maxDiff;
    CollisionPoly* floor;s32 id;
    f32 y=LuminaryFloor(play,probe,&floor,&id);
    return y>BGCHECK_Y_MIN&&fabsf(y-pos.y)<=maxDiff&&LuminarySafePoly(play,floor,id);
}
static int ZephyrClear(PlayState* play,Vec3f from,Vec3f to,f32 height) {
    if(!ZephyrRoomReady(play)||!LuminaryDoorClear(play,from,to))return 0;
    from.y+=height;to.y+=height;
    return LuminaryLineClear(play,from,to);
}
static void ZephyrDisplace(PlayState* play,Actor* target,Vec3f dir,f32 force) {
    /* Native OC displacement is not a warp. Only grounded, dry, static-safe
     * targets are moved; never force actors across a ledge or solid wall. */
    if(!(target->bgCheckFlags&BGCHECKFLAG_GROUND)||(target->bgCheckFlags&BGCHECKFLAG_WATER)||
        !LuminarySafePoly(play,target->floorPoly,target->floorBgId))return;
    Vec3f from=target->world.pos,to=LuminaryAdd(from,dir,force+6.0f);
    if(!ZephyrClear(play,from,to,10.0f)||!ZephyrDryFloor(play,to,8.0f))return;
    Vec3f* d=&target->colChkInfo.displacement;
    if(fabsf(d->x)>4.0f||fabsf(d->z)>4.0f)return;
    d->x+=dir.x*force;d->z+=dir.z*force;
}
static int ZephyrRegisterStrike(PlayState* play,Player* p,Actor* target,int index) {
    ZephyrStrike* s=&sZephyr.strikes[index];
    if(s->registered|| (s->frame==play->gameplayFrames&&s->hit.base.actor))return 0;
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
    s->hit.dim.pos.x=(s16)center.x;s->hit.dim.pos.y=(s16)(center.y-22.0f);s->hit.dim.pos.z=(s16)center.z;
    s->frame=play->gameplayFrames;s->id=target->id;s->intended=target;
    if(CollisionCheck_SetAT(play,&play->colChkCtx,&s->hit.base)<0){
        s->hit.base.atFlags&=~AT_ON;s->intended=NULL;return 0;
    }
    s->registered=1;return 1;
}
static Actor* ZephyrFirstEnemy(PlayState* play) {
#ifdef HYDRO_HOST_MM
    return play->actorCtx.actorLists[ACTORCAT_ENEMY].first;
#else
    return play->actorCtx.actorLists[ACTORCAT_ENEMY].head;
#endif
}
static void ZephyrSweep(PlayState* play,Player* p) {
    Vec3f origin=p->actor.world.pos,forward=ZephyrDir(p->actor.shape.rot.y);
    int scanned=0,struck=0;
    for(Actor* target=ZephyrFirstEnemy(play);target&&struck<ZEPHYR_STRIKES&&scanned++<ZEPHYR_SCAN_LIMIT;target=target->next){
        if(!ZephyrEnemy(play,target))continue;
        Vec3f d=LuminaryDelta(target->world.pos,origin);
        if(fabsf(d.y)>Player_GetHeight(p)*1.15f)continue;
        d.y=0;f32 distance=LuminaryLength(d);
        if(distance<1.0f||distance>110.0f)continue;
        Vec3f dir=LuminaryNormalize(d,forward);
        if(dir.x*forward.x+dir.z*forward.z<0.65f)continue;
        if(!ZephyrClear(play,origin,target->world.pos,Player_GetHeight(p)*0.48f))continue;
        if(ZephyrRegisterStrike(play,p,target,struck)){
            ZephyrDisplace(play,target,dir,5.0f);
            ++struck;
        }
    }
    Player_PlaySfx(p,NA_SE_EV_PASS_AIR);
}
static int ZephyrMakeVortex(PlayState* play,Player* p) {
    Vec3f from=p->actor.world.pos,direction=ZephyrDir(p->actor.shape.rot.y);
    for(int reach=84;reach>=28;reach-=28){
        Vec3f center=LuminaryAdd(from,direction,reach);
        Vec3f probe=center;probe.y+=24.0f;
        CollisionPoly* floor;s32 id;f32 y=LuminaryFloor(play,probe,&floor,&id);
        if(y<=BGCHECK_Y_MIN||fabsf(y-from.y)>18.0f||!LuminarySafePoly(play,floor,id))continue;
        center.y=y+1;
        if(!ZephyrDryFloor(play,center,6.0f)||!ZephyrClear(play,from,center,24.0f))continue;
        Vec3f waist=center;waist.y+=24.0f;
        if(BgCheck_SphVsFirstPoly(&play->colCtx,&waist,14.0f))continue;
        sZephyr.vortex=center;return 1;
    }
    return 0;
}
static void ZephyrVortex(PlayState* play,Player* p) {
    if(!sZephyr.vortexValid||LuminaryLength(LuminaryDelta(sZephyr.vortex,p->actor.world.pos))>150.0f||
        !ZephyrClear(play,p->actor.world.pos,sZephyr.vortex,24.0f)||!ZephyrDryFloor(play,sZephyr.vortex,6.0f)){
        sZephyr.vortexValid=0;ZephyrActions_Recover(&sZephyr.actions);return;
    }
    int scanned=0,affected=0,struck=0;
    int pulse=sZephyr.actions.ticks==0||sZephyr.actions.ticks==ZEPHYR_VORTEX_TICKS/2;
    for(Actor* target=ZephyrFirstEnemy(play);target&&affected<ZEPHYR_STRIKES&&scanned++<ZEPHYR_SCAN_LIMIT;target=target->next){
        if(!ZephyrEnemy(play,target))continue;
        Vec3f d=LuminaryDelta(sZephyr.vortex,target->world.pos);
        if(fabsf(d.y)>30.0f)continue;
        d.y=0;f32 distance=LuminaryLength(d);
        if(distance>100.0f||!ZephyrClear(play,sZephyr.vortex,target->world.pos,24.0f))continue;
        /* A vortex may hit at most twice during its entire lifespan. No
         * per-tick contact damage, and use the same exact-target AT guard. */
        if(pulse&&distance<=70.0f&&struck<ZEPHYR_STRIKES&&ZephyrRegisterStrike(play,p,target,struck))++struck;
        if(distance>=20.0f)
            ZephyrDisplace(play,target,LuminaryNormalize(d,(Vec3f){0,0,1}),distance>35.0f?2.2f:1.0f);
        ++affected;
    }
}
/* Same quiet moving wind bed through both dash and glide (no audible
 * stop/start at their pose transition). One independent source at the
 * placed vortex, never a source per enemy. Validated phases only. */
static void ZephyrUpdateAudio(PlayState* play,Player* p,int allowed,int aerial) {
    if(allowed&&aerial&&(sZephyr.actions.phase==ZEPHYR_DASH||sZephyr.actions.phase==ZEPHYR_GLIDE)){
        Vec3f pos=p->actor.world.pos;pos.y+=Player_GetHeight(p)*.55f;
        MedallionLoop_Update(play,&sZephyr.glideSound,&pos,NA_SE_EV_FLYING_AIR,.28f);
    }else MedallionLoop_Stop(&sZephyr.glideSound);
    if(allowed&&sZephyr.vortexValid&&sZephyr.actions.phase==ZEPHYR_VORTEX)
        MedallionLoop_Update(play,&sZephyr.vortexSound,&sZephyr.vortex,NA_SE_EV_WIND_TRAP,.36f);
    else MedallionLoop_Stop(&sZephyr.vortexSound);
}
static void ZephyrFilter(Input* pad,u32 mask) {
    sZephyr.filtered=1;sZephyr.filteredMask=mask;
    sZephyr.savedCur=pad->cur.button;sZephyr.savedPress=pad->press.button;sZephyr.savedRel=pad->rel.button;
    pad->cur.button&=~mask;pad->press.button&=~mask;pad->rel.button&=~mask;
}
static void ZephyrBeginInput(PlayState* play,Player* p) {
    if(p!=GET_PLAYER(play)||sZephyr.owner!=p)return;
    if(!ZephyrRoomReady(play)||!ZephyrActive(p)||(p->stateFlags1&PLAYER_STATE1_DEAD)){
        ZephyrReset(p);return;
    }
    Input* pad=&play->state.input[0];
    int allowed=HydroControls(play,p)&&Player_BanjoHasGameplayInput(play,p),grounded=!!(p->actor.bgCheckFlags&BGCHECKFLAG_GROUND);
    int aerial=ZephyrNativeIsAerial(p),canVault=grounded&&ZephyrNativeCanLaunch(play,p)&&
        LuminaryGrounded(p)&&LuminarySafePoly(play,p->actor.floorPoly,p->actor.floorBgId);
    sZephyr.firstPerson=HydroFirstPerson(play);
    u32 exitButton=0;
    if(allowed&&!(pad->cur.button&BTN_L)){
#ifdef HYDRO_HOST_MM
        for(int i=1;i<4;++i)if((pad->press.button&sPlayerItemButtons[i])&&
            Player_GetItemOnButton(play,p,(EquipSlot)i)==ITEM_MEDALLION_FOREST)exitButton|=sPlayerItemButtons[i];
        if(CVarGetInteger("gEnhancements.Dpad.DpadEquips",0))
            for(int i=0;i<4;++i)if((pad->press.button&sDpadItemButtons[i])&&
                Player_Dpad_GetItemOnButton(play,p,(DpadEquipSlot)i)==ITEM_MEDALLION_FOREST)exitButton|=sDpadItemButtons[i];
#else
        const u16 buttons[]={BTN_B,BTN_CLEFT,BTN_CDOWN,BTN_CRIGHT,BTN_DUP,BTN_DDOWN,BTN_DLEFT,BTN_DRIGHT};
        for(int i=1;i<8;++i)if((pad->press.button&buttons[i])&&Player_GetItemOnButton(play,i)==ITEM_MEDALLION_FOREST)
            exitButton|=buttons[i];
#endif
    }
    if(exitButton){Player_PlaySfx(p,NA_SE_PL_MAGIC_WIND_VANISH);ZephyrReset(p);ZephyrFilter(pad,exitButton|BTN_B|BTN_R);return;}
    int interrupted=play->state.frames-sZephyr.lastFrame>1||LuminaryHealth()<sZephyr.health||
                       (p->cylinder.base.acFlags&AC_HIT);
    sZephyr.lastFrame=play->state.frames;sZephyr.health=LuminaryHealth();
    int castAllowed=allowed&&!interrupted&&!sZephyr.firstPerson&&!(pad->cur.button&BTN_L)&&(grounded||aerial);
    sZephyr.flightAllowed=castAllowed;
    sZephyr.glideHeld=!!(pad->cur.button&BTN_A);
    ZephyrStopStrikes();
#ifdef HYDRO_HOST_MM
    Lib_GetControlStickData(&sZephyr.stickMagnitude,&sZephyr.stickYaw,pad);
#else
    func_80077D10(&sZephyr.stickMagnitude,&sZephyr.stickYaw,pad);
#endif
    sZephyr.stickYaw=(s16)(sZephyr.stickYaw+Camera_GetInputDirYaw(GET_ACTIVE_CAM(play)));
    if(sZephyr.stickMagnitude<8.0f)sZephyr.stickYaw=p->actor.shape.rot.y;
    if(sZephyr.launchTicks)--sZephyr.launchTicks;
    if(sZephyr.riseBlendTicks)--sZephyr.riseBlendTicks;
    if(sZephyr.landTicks)--sZephyr.landTicks;
    if(grounded&&sZephyr.wasAerial&&sZephyr.poseWeight)sZephyr.landTicks=7;
    sZephyr.wasAerial=aerial;
    ZephyrActions before=sZephyr.actions;
    unsigned event=ZephyrActions_Tick(&sZephyr.actions,castAllowed,grounded,aerial,canVault,
        !!(pad->cur.button&BTN_R),!!(pad->press.button&BTN_R),!!(pad->rel.button&BTN_R),
        !!(pad->cur.button&BTN_A),!!(pad->cur.button&BTN_B),!!(pad->press.button&BTN_B),
        !!(pad->rel.button&BTN_B));
    /* Gather on the threshold crossing, not each held tick. */
    if(castAllowed&&((sZephyr.actions.phase==ZEPHYR_ATTACK_CHARGE&&sZephyr.actions.ticks==6&&
                     (before.phase!=ZEPHYR_ATTACK_CHARGE||before.ticks<6))||
                    (sZephyr.actions.phase==ZEPHYR_VAULT_GATHER&&sZephyr.actions.ticks==6&&
                     (before.phase!=ZEPHYR_VAULT_GATHER||before.ticks<6))))
        Player_PlaySfx(p,NA_SE_PL_MAGIC_WIND_NORMAL);
    if(event==ZEPHYR_VAULT_EVENT){
        Vec3f probe=p->actor.world.pos;CollisionPoly* ceiling;s32 id;f32 ceilingY;
        if(!BgCheck_EntityCheckCeiling(&play->colCtx,&ceilingY,&probe,Player_GetHeight(p)+18.0f,&ceiling,&id,&p->actor)&&
           ZephyrNativeLaunch(play,p,13.0f)){
            sZephyr.launchTicks=14;sZephyr.wasAerial=1;
            Player_PlaySfx(p,NA_SE_PL_MAGIC_WIND_WARP);
        }else LuminaryError();
    }
    if(event==ZEPHYR_DASH_EVENT){
        sZephyr.dashYaw=sZephyr.stickYaw;
        if(sZephyr.launchTicks)sZephyr.riseBlendTicks=4;
        sZephyr.launchTicks=0;Player_PlaySfx(p,NA_SE_PL_MAGIC_WIND_WARP);
    }
    if(sZephyr.actions.phase==ZEPHYR_GLIDE&&sZephyr.launchTicks){
        sZephyr.riseBlendTicks=4;sZephyr.launchTicks=0;
    }
    if(event==ZEPHYR_SWEEP_EVENT)ZephyrSweep(play,p);
    if(event==ZEPHYR_VORTEX_EVENT){
        sZephyr.vortexValid=ZephyrMakeVortex(play,p);
        if(!sZephyr.vortexValid){ZephyrActions_Recover(&sZephyr.actions);LuminaryError();}
        else SoundSource_PlaySfxAtFixedWorldPos(play,&sZephyr.vortex,20,NA_SE_EV_PASS_AIR);
    }
    if(sZephyr.actions.phase==ZEPHYR_VORTEX&&canVault)ZephyrVortex(play,p);
    else {
        sZephyr.vortexValid=0;
        if(sZephyr.actions.phase==ZEPHYR_VORTEX)ZephyrActions_Recover(&sZephyr.actions);
    }
    ZephyrUpdateAudio(play,p,castAllowed,aerial);
    int posed=castAllowed&&(sZephyr.actions.phase==ZEPHYR_DASH||sZephyr.actions.phase==ZEPHYR_GLIDE||
                            sZephyr.launchTicks||sZephyr.landTicks);
    if(posed)sZephyr.poseWeight=sZephyr.poseWeight>221?255:sZephyr.poseWeight+34;
    else sZephyr.poseWeight=sZephyr.poseWeight<40?0:sZephyr.poseWeight-40;
    if(!castAllowed){sZephyr.launchTicks=sZephyr.landTicks=sZephyr.poseWeight=sZephyr.riseBlendTicks=0;}
    /* Form owns B/R; airborne A is consumed only when it's actually a glide
     * control, never a grounded talk/open/pickup or a native ledge action. Z
     * and L chord pass through unchanged. */
    if(allowed&&!sZephyr.firstPerson&&!(pad->cur.button&BTN_L))
        ZephyrFilter(pad,BTN_B|BTN_R|((aerial&&(pad->cur.button&BTN_A))?BTN_A:0));
}
static void ZephyrEndInput(PlayState* play,Player* p) {
    if(!sZephyr.filtered||p!=GET_PLAYER(play))return;
    Input* pad=&play->state.input[0];
    pad->cur.button=(pad->cur.button&~sZephyr.filteredMask)|(sZephyr.savedCur&sZephyr.filteredMask);
    pad->press.button=(pad->press.button&~sZephyr.filteredMask)|(sZephyr.savedPress&sZephyr.filteredMask);
    pad->rel.button=(pad->rel.button&~sZephyr.filteredMask)|(sZephyr.savedRel&sZephyr.filteredMask);
    sZephyr.filtered=0;
}
static f32 ZephyrBeforeMove(PlayState* play,Player* p) {
    f32 old=p->actor.gravity;
    if(!ZephyrActive(p)||!sZephyr.flightAllowed||!ZephyrRoomReady(play)||!HydroControls(play,p)||
        !Player_BanjoHasGameplayInput(play,p)||!ZephyrNativeIsAerial(p)||HydroFirstPerson(play))return old;
    int dash=sZephyr.actions.phase==ZEPHYR_DASH,glide=sZephyr.actions.phase==ZEPHYR_GLIDE;
    if(!dash&&!glide)return old;
    f32 glideSpeed=sZephyr.stickMagnitude<8.0f?2.0f:6.4f;
    f32 exitSpeed=sZephyr.glideHeld?glideSpeed:6.0f;
    f32 t=LuminarySmooth(sZephyr.actions.ticks/(f32)(ZEPHYR_DASH_TICKS-1));
    f32 speed=dash?14.0f-(14.0f-exitSpeed)*t:glideSpeed;
    s16 yaw=dash?sZephyr.dashYaw:sZephyr.stickYaw;
    Vec3f from=p->actor.world.pos,to=LuminaryAdd(from,ZephyrDir(yaw),speed*2.0f+8.0f);
    if(!ZephyrClear(play,from,to,Player_GetHeight(p)*0.52f)){
        if(dash){ZephyrActions_Cancel(&sZephyr.actions);MedallionLoop_Stop(&sZephyr.glideSound);}
        speed=0.0f;
    }
#ifdef HYDRO_HOST_MM
    p->actor.speed=speed;
#else
    p->actor.speedXZ=speed;
#endif
    p->actor.world.rot.y=yaw;
    p->actor.shape.rot.y=yaw;
    p->yaw=yaw;
    /* Dash is lateral only; neither ability adds positive Y velocity.
     * Glide reduces descent without creating flight or increasing altitude. */
    if(p->actor.velocity.y<0.0f){
        f32 terminal=dash?-4.0f:-2.0f;
        if(p->actor.velocity.y<terminal)p->actor.velocity.y=terminal;
        p->actor.gravity=dash?-0.4f:-0.24f;
        if(glide){p->fallStartHeight=(s16)p->actor.world.pos.y;p->fallDistance=0;}
    }
    return old;
}
static void ZephyrAfterMove(Player* p,f32 oldGravity) {
    p->actor.gravity=oldGravity;
}

/* Original Din R4 local native limb targets (approved prototype export).
 * Indices match both native humanoid skeletons. Root and wrists remain native;
 * no reinterpretation of a world-space quaternion or hand flip. */
static const u8 sZephyrPoseLimbs[]={4,5,6,7,8,9,14,15,17,18};
static const Vec3s sZephyrGlidePose[]={
    {1757,1450,-11422},{403,867,9799},{-1435,-721,-10653},{-2351,-802,-429},{-7,665,-438},
    {1606,529,-8743},{-3625,-10121,-28534},{-513,-5796,-1405},{3054,10449,-27656},{3427,10128,3093}
};
static const Vec3s sZephyrVaultPose[]={
    {2006,1343,-9393},{862,1935,11041},{1135,-907,-19462},{-2059,-1302,-4594},{-581,-1443,10127},
    {-1558,544,-23288},{-4595,-9253,-26716},{-87,7420,-5493},{5232,10253,-24443},{2365,-8946,-9238}
};
static const Vec3s sZephyrRisePose[]={
    {2122,1152,-9103},{532,1247,9791},{-1528,-625,-10492},{-2426,-806,1390},{10,619,-15},
    {1493,591,-9653},{-4577,-8817,-26551},{1025,-10538,-6033},{2995,8168,-26722},{2176,13326,-674}
};
static const Vec3s sZephyrLandPose[]={
    {1838,1326,-11380},{1239,2168,12955},{1257,-915,-19790},{-1942,-1370,-5963},{-922,-1694,12308},
    {-1806,404,-24495},{-3143,-8816,-28938},{-107,18,-12882},{3357,7970,-25995},{-1741,2965,-16152}
};
static s16 ZephyrBlendAngle(s16 a,s16 b,f32 weight) {
    return (s16)(a+(s32)((s16)(b-a)*weight));
}
void Zephyr_PoseLimb(Player* p,int limb,Vec3s* rot) {
    if(!ZephyrActive(p)||sZephyr.firstPerson)return;
    ZephyrActions* a=&sZephyr.actions;
    const Vec3s* target=sZephyrGlidePose;
    const Vec3s* previous=NULL;f32 transition=1.0f;
    f32 blend=sZephyr.poseWeight/255.0f;
    if(a->phase==ZEPHYR_VAULT_GATHER){
        target=sZephyrVaultPose;blend=LuminarySmooth(a->ticks/(f32)ZEPHYR_VAULT_HOLD_TICKS);
    }else if(sZephyr.landTicks){
        target=sZephyrLandPose;previous=sZephyrGlidePose;
        transition=LuminarySmooth((7-sZephyr.landTicks)/3.0f);
        blend=sZephyr.landTicks>=3?1.0f:sZephyr.landTicks/3.0f;
    }else if(sZephyr.launchTicks){
        target=sZephyrRisePose;
    }else if(sZephyr.riseBlendTicks){
        previous=sZephyrRisePose;
        transition=LuminarySmooth((4-sZephyr.riseBlendTicks)/4.0f);
    }
    if(blend>0.0f){
        for(int i=0;i<(int)sizeof(sZephyrPoseLimbs);++i)if(limb==sZephyrPoseLimbs[i]){
            Vec3s goal=target[i];
            if(previous){
                goal.x=ZephyrBlendAngle(previous[i].x,goal.x,transition);
                goal.y=ZephyrBlendAngle(previous[i].y,goal.y,transition);
                goal.z=ZephyrBlendAngle(previous[i].z,goal.z,transition);
            }
            rot->x=ZephyrBlendAngle(rot->x,goal.x,blend);
            rot->y=ZephyrBlendAngle(rot->y,goal.y,blend);
            rot->z=ZephyrBlendAngle(rot->z,goal.z,blend);
            return;
        }
    }
    if(limb!=14&&limb!=15&&limb!=17&&limb!=18)return;
    f32 cast=0.0f;
    if(a->phase==ZEPHYR_ACTIVATE)cast=Math_SinS((s16)(s32)(a->ticks*0x8000/ZEPHYR_ACTIVATE_TICKS));
    else if(a->phase==ZEPHYR_ATTACK_CHARGE)cast=0.35f+0.65f*LuminarySmooth(a->ticks/(f32)ZEPHYR_VORTEX_CHARGE_TICKS);
    else if(a->phase==ZEPHYR_SWEEP)cast=1.0f-LuminarySmooth(a->ticks/(f32)ZEPHYR_ATTACK_RECOVERY);
    else if(a->phase==ZEPHYR_VORTEX)cast=1.0f-LuminarySmooth(a->ticks/(f32)ZEPHYR_VORTEX_TICKS);
    rot->z+=(s16)(cast*(limb<17?1:-1)*(limb==14||limb==17?0x1200:0x0900));
    if(limb==14||limb==17)rot->x+=(s16)(cast*0x0600);
}

/* Retain a small finite native draw budget. Original wind strips use a
 * feathered center and camera-facing transverse edges, no new textures. */
static const u8 sZephyrKeys[24]={0};
static Vec3f ZephyrWispPoint(Vec3f center,s16 angle,f32 u,f32 r0,f32 r1,f32 height,f32 turns) {
    f32 r=r0+(r1-r0)*u;
    s16 phase=(s16)(s32)(angle+u*turns*65536.0f);
    return (Vec3f){center.x+Math_SinS(phase)*r,center.y+height*u,center.z+Math_CosS(phase)*r};
}
static void ZephyrWisp(PlayState* play,Gfx** dl,Vec3f center,s16 angle,f32 r0,f32 r1,
                       f32 height,f32 turns,f32 width,u8 alpha,int key) {
    if(!alpha)return;
    Vtx* v=LuminaryAllocVtx(play->state.gfxCtx,30);
    if(!v)return;
    Vec3f camera=Play_GetCamera(play,CAM_ID_MAIN)->eye;
    for(int i=0;i<10;++i){
        f32 u=i/9.0f,bell=Math_SinS((s16)(s32)(u*32768.0f));
        Vec3f point=ZephyrWispPoint(center,angle,u,r0,r1,height,turns);
        Vec3f tangent=LuminaryDelta(ZephyrWispPoint(center,angle,u+0.01f,r0,r1,height,turns),
            ZephyrWispPoint(center,angle,u-0.01f,r0,r1,height,turns));
        Vec3f view=LuminaryDelta(camera,point);
        Vec3f side=LuminaryNormalize((Vec3f){tangent.y*view.z-tangent.z*view.y,
            tangent.z*view.x-tangent.x*view.z,tangent.x*view.y-tangent.y*view.x},(Vec3f){1,0,0});
        for(int j=0;j<3;++j){
            Vec3f local=LuminaryDelta(LuminaryAdd(point,side,(j-1)*width*(0.08f+0.92f*bell)),center);
            v[i*3+j]=(Vtx)VTX((s16)local.x,(s16)local.y,(s16)local.z,0,0,
                126+(i*9),255,180+(i*5),j==1?(u8)(alpha*bell):0);
        }
    }
    FrameInterpolation_RecordOpenChild(&sZephyrKeys[key],0);
    Matrix_Translate(center.x,center.y,center.z,MTXMODE_NEW);
    if(LuminaryMatrix(play,dl)){
        gSPVertex((*dl)++,(uintptr_t)v,30,0);
        for(int i=0;i<9;++i)for(int j=0;j<2;++j){
            int k=i*3+j;gSP2Triangles((*dl)++,k,k+1,k+4,0,k,k+4,k+3,0);
        }
        gSPPopMatrix((*dl)++,G_MTX_MODELVIEW);
    }
    FrameInterpolation_RecordCloseChild();
}
static void ZephyrDraw(PlayState* play,Player* p,int localBody) {
    if(!localBody||p!=GET_PLAYER(play)||!ZephyrActive(p)||sZephyr.firstPerson||p->actor.scale.y<=0.0f)return;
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
    f32 h=Player_GetHeight(p);
    s16 phase=(s16)(play->gameplayFrames*0x1200u);
    ZephyrActions* a=&sZephyr.actions;
    if(a->phase==ZEPHYR_ACTIVATE||a->phase==ZEPHYR_VAULT_GATHER||sZephyr.launchTicks){
        f32 opacity=a->phase==ZEPHYR_ACTIVATE?
            Math_SinS((s16)(s32)(a->ticks*32768.0f/ZEPHYR_ACTIVATE_TICKS)):
            (sZephyr.launchTicks?sZephyr.launchTicks/14.0f:0.25f+0.75f*a->ticks/ZEPHYR_VAULT_HOLD_TICKS);
        for(int i=0;i<3;++i)ZephyrWisp(play,&POLY_XLU_DISP,base,phase+i*0x5555,
            h*0.4f,h*0.12f,h*1.25f,0.85f,4.2f,(u8)(210*opacity),i);
    }
    if(a->phase==ZEPHYR_DASH||a->phase==ZEPHYR_GLIDE){
        int dash=a->phase==ZEPHYR_DASH;
        Vec3f forward=ZephyrDir(dash?sZephyr.dashYaw:p->actor.shape.rot.y);
        Vec3f start=base;start.y+=h*0.6f;
        Vec3f tailPos=LuminaryAdd(start,forward,dash?-h*2.1f:-h*0.8f);
        tailPos.y-=h*0.22f;
        const u8 color[]={150,255,196},bright[]={216,255,235};
        int count=dash?5:2;
        for(int i=0;i<count;++i){
            Vec3f side={forward.z,0,-forward.x};
            Vec3f origin=LuminaryAdd(start,side,(i-(count-1)*0.5f)*h*0.12f);
            Vec3f end=LuminaryAdd(tailPos,side,(i-(count-1)*0.5f)*h*0.20f);
            /* Shared geometry helper, dedicated reserved keys 15..19; no
             * Soulweaver draw is active simultaneously. Strong dash wake. */
            SoulweaverRibbon(play,&POLY_XLU_DISP,origin,end,0,1,dash?5.3f:3.2f,
                dash?3.0f:1.0f,(i-(count-1)*0.5f)*3.0f,dash?5.0f:2.0f,
                phase+i*0x2400,i%2?bright:color,dash?218:145,15+i);
        }
    }
    if(a->phase==ZEPHYR_ATTACK_CHARGE){
        Vec3f waist=base;waist.y+=h*0.55f;
        ZephyrWisp(play,&POLY_XLU_DISP,waist,phase,10.0f,24.0f,10.0f,0.95f,3.4f,
            (u8)(90+130*a->ticks/ZEPHYR_VORTEX_CHARGE_TICKS),4);
    }
    if(a->phase==ZEPHYR_SWEEP){
        Vec3f waist=base;waist.y+=h*0.52f;
        f32 u=a->ticks/(f32)ZEPHYR_ATTACK_RECOVERY;
        for(int i=0;i<3;++i)ZephyrWisp(play,&POLY_XLU_DISP,waist,
            p->actor.shape.rot.y-0x2200+i*0x0200,32.0f+u*70.0f,45.0f+u*70.0f,
            (i-1)*6.0f,0.28f,6.0f,(u8)(220*(1.0f-u)),5+i);
    }
    if(a->phase==ZEPHYR_VORTEX&&sZephyr.vortexValid){
        f32 fade=1.0f-a->ticks/(f32)ZEPHYR_VORTEX_TICKS;
        for(int i=0;i<4;++i)ZephyrWisp(play,&POLY_XLU_DISP,sZephyr.vortex,
            phase+i*0x4000,h*0.82f,h*0.16f,h*1.45f,1.4f,5.8f,(u8)(180*fade+45),8+i);
    }
    Matrix_Pop();
#ifdef HYDRO_HOST_MM
    Gfx_SetupDL25_Xlu(gfxCtx);
#else
    Gfx_SetupDL_25Xlu(gfxCtx);
#endif
    CLOSE_DISPS(gfxCtx);
}
#undef ZEPHYR_STRIKES
#undef ZEPHYR_SCAN_LIMIT
