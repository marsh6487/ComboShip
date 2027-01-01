/* Private to each native player TU, included after LuminaryPlayer.inc.
 * The echo is always a render-only skeleton; only these bounded player-owned
 * collision probes can cause damage. No actor, OC, switch, or room ownership. */
#include "combo/gameplay/soulweaver/SoulweaverActions.h"
#define SOUL_REACH 210.0f
#define SOUL_ECHO_ALPHA 184
#define SOUL_BOLT_COUNT 2
typedef struct SoulweaverBolt {
    ColliderCylinder hit;
    Vec3f pos, prev, direction;
    u8 life, registered, charged;
} SoulweaverBolt;
static struct {
    PlayState* play;
    Player* owner;
    SoulweaverActions actions;
    MedallionLoop bodyLoop, echoLoop;
    u8 echoManifested;
    SoulweaverBolt bolts[SOUL_BOLT_COUNT];
    Vec3f echo, marker, target, swapOrigin, swapTarget;
    s16 echoYaw;
    s32 room, health;
    u32 lastFrame, filteredMask, savedCur, savedPress, savedRel;
    u8 active, stationed, echoValid, targetValid, firstPerson, filtered, swapCommitted;
} sSoulweaver;
static int SoulweaverOwned(void) {
#ifdef HYDRO_HOST_MM
    return (Nei_Save()->ootQuestItems & (1u << OOT_QUEST_MEDALLION_SPIRIT)) != 0;
#else
    return CHECK_QUEST_ITEM(QUEST_MEDALLION_SPIRIT) != 0;
#endif
}
static int SoulweaverActive(Player* p) {
    return sSoulweaver.active && sSoulweaver.owner == p && HydroEnabled() && SoulweaverOwned() && HydroHuman(p);
}
static int SoulweaverBodyReady(Player* p) {
    return SoulweaverActive(p) && (sSoulweaver.actions.phase != SOUL_ACTIVATE ||
           sSoulweaver.actions.ticks >= SOUL_ACTIVATE_TICKS / 2);
}
static u8 SoulweaverBodyOpacity(Player* p) {
    if (!SoulweaverActive(p) || sSoulweaver.actions.phase != SOUL_SWAP) return 255;
    int t = sSoulweaver.actions.ticks - SOUL_SWAP_MIDPOINT;
    if (t < 0) t = -t;
    return (u8)(255 * t / SOUL_SWAP_MIDPOINT);
}
static void SoulweaverStopBolts(void) {
    for (int i=0; i<SOUL_BOLT_COUNT; ++i) {
        SoulweaverBolt* bolt=&sSoulweaver.bolts[i];
        bolt->life=0;
        /* CollisionCheck may retain &base until its next pass. Never free or
         * overwrite currently registered storage; make the old AT inert. */
        bolt->hit.base.atFlags &= ~AT_ON;
    }
}
static void SoulweaverReset(Player* p) {
    if (sSoulweaver.owner != p) return;
    MedallionLoop_Stop(&sSoulweaver.bodyLoop);
    MedallionLoop_Stop(&sSoulweaver.echoLoop);
    sSoulweaver.echoManifested=0;
    SoulweaverStopBolts();
    sSoulweaver.active=sSoulweaver.stationed=sSoulweaver.echoValid=sSoulweaver.targetValid=0;
    sSoulweaver.owner=NULL;
    sSoulweaver.play=NULL;
    SoulweaverActions_Cancel(&sSoulweaver.actions);
}
static int SoulweaverUseItem(PlayState* play, Player* p, s32 item) {
    if (p != GET_PLAYER(play) || !HydroEnabled() || (play->state.input[0].cur.button&BTN_L)) return 0;
    if (item != ITEM_MEDALLION_SPIRIT) {
        if (sMedallionExplicitItemUse && item != ITEM_NONE && SoulweaverActive(p))
            SoulweaverReset(p);
        return 0;
    }
    if (SoulweaverActive(p)) { Player_PlaySfx(p,NA_SE_OC_SECRET_WARP_OUT); SoulweaverReset(p); return 1; }
    /* An alternative spell request never falls back to the original SW97 actor. */
    if (!SoulweaverOwned() || !HydroControls(play,p) || !ItemMagic_HasEnough(play,SOUL_ENTRY_COST)) {
        LuminaryError();
        return 1;
    }
    HydroReset(p);
    PyrebornReset(p);
    LuminaryReset(p);
    ItemMagic_Consume(play,SOUL_ENTRY_COST);
    sSoulweaver.play=play;
    sSoulweaver.owner=p;
    sSoulweaver.room=play->roomCtx.curRoom.num;
    sSoulweaver.active=1;
    sSoulweaver.stationed=sSoulweaver.echoValid=sSoulweaver.targetValid=sSoulweaver.firstPerson=0;
    sSoulweaver.lastFrame=play->state.frames;
    sSoulweaver.health=LuminaryHealth();
    sSoulweaver.swapCommitted=sSoulweaver.echoManifested=0;
    SoulweaverActions_Enter(&sSoulweaver.actions);
    Player_PlaySfx(p,NA_SE_PL_MAGIC_SOUL_FLASH);
    Player_UseItem(play,p,ITEM_NONE);
    return 1;
}
static int SoulweaverValidate(PlayState* play,Player* p,Vec3f candidate,Vec3f* out,int exact,int strictRoom) {
    /* Shares Luminary's native dry-floor, full footprint, clearance, doorway,
     * occupancy and sweep checks; only short visual following may use multi-room
     * scenes, never stationing or displacement. */
    return LuminaryValidateTargetContext(play,p,candidate,out,exact,sSoulweaver.play,
        sSoulweaver.room,strictRoom,strictRoom?45.0f:35.0f,strictRoom?SOUL_REACH:90.0f);
}
/* Cheap visual-only maintenance. A short grounded point is checked against
 * static floor, water, waist clearance, occupancy and the closed-door sweep.
 * A full footprint/ceiling/nine-ray test still runs before any projectile
 * from the echo and every placement/swap start/commit. */
static int SoulweaverVisualPoint(PlayState* play,Player* p,Vec3f candidate,Vec3f* out,int exact) {
    if(play!=sSoulweaver.play||sSoulweaver.room!=play->roomCtx.curRoom.num||
       play->roomCtx.curRoom.num<0||play->roomCtx.status||play->roomCtx.prevRoom.num>=0||!LuminaryGrounded(p))return 0;
    Vec3f source=p->actor.world.pos,probe=candidate;
    f32 requestedY=candidate.y;
    f32 h=Player_GetHeight(p),r=h*0.25f>14.0f?h*0.25f:14.0f;
    probe.y=exact?candidate.y+12.0f:source.y+h*0.7f+8.0f;
    CollisionPoly* floor;
    s32 bgId;
    f32 y=LuminaryFloor(play,probe,&floor,&bgId);
    if(y<=BGCHECK_Y_MIN||!LuminarySafePoly(play,floor,bgId))return 0;
    candidate.y=y+1.0f;
    f32 distance=LuminaryLength(LuminaryDelta(candidate,source));
    if(distance<35.0f||distance>(exact?SOUL_REACH:90.0f)||
       candidate.y-source.y>h*0.7f||source.y-candidate.y>h*1.2f||
       (exact&&fabsf(candidate.y-requestedY)>2.5f))return 0;
    f32 waterY=candidate.y;WaterBox* water;
    if(WaterBox_GetSurface1(play,&play->colCtx,candidate.x,candidate.z,&waterY,&water)&&waterY>=candidate.y-3.0f)
        return 0;
    if(!LuminaryDoorClear(play,source,candidate)||!LuminaryDestinationFree(play,p,candidate))return 0;
    Vec3f a=source,b=candidate;a.y+=h*0.62f;b.y+=h*0.62f;
    if(!LuminaryLineClear(play,a,b)||BgCheck_SphVsFirstPoly(&play->colCtx,&b,r))return 0;
    a.y=source.y+8.0f;b.y=candidate.y+8.0f;
    if(!LuminaryLineClear(play,a,b))return 0;
    *out=candidate;
    return 1;
}
static void SoulweaverFollow(PlayState* play,Player* p) {
    Vec3f source=p->actor.world.pos;
    Vec3f dir={Math_SinS(p->actor.shape.rot.y),0,Math_CosS(p->actor.shape.rot.y)};
    Vec3f lateral={dir.z,0,-dir.x};
    sSoulweaver.echoValid=0;
    /* Close companion shoulder offsets, then alternate side if obstructed.
     * Every visual position is freshly checked against the loaded room. */
    for(int side=1;side>=-1;side-=2) {
        Vec3f candidate=LuminaryAdd(LuminaryAdd(source,dir,-44.0f),lateral,side*46.0f);
        if (SoulweaverVisualPoint(play,p,candidate,&sSoulweaver.echo,0)) {
            sSoulweaver.echoValid=1;
            return;
        }
    }
}
static void SoulweaverAim(PlayState* play,Player* p) {
    Vec3f dir={Math_SinS(p->actor.shape.rot.y),0,Math_CosS(p->actor.shape.rot.y)};
    Camera* cam=Play_GetCamera(play,CAM_ID_MAIN);
    Vec3f camDir=LuminaryNormalize(LuminaryDelta(cam->at,cam->eye),dir);
    f32 reach=170.0f+camDir.y*130.0f;
    if(reach<75.0f)reach=75.0f;
    if(reach>SOUL_REACH-2.0f)reach=SOUL_REACH-2.0f;
    sSoulweaver.marker=LuminaryAdd(p->actor.world.pos,dir,reach);
    sSoulweaver.targetValid=SoulweaverValidate(play,p,sSoulweaver.marker,&sSoulweaver.target,0,1);
    if(sSoulweaver.targetValid)sSoulweaver.marker=sSoulweaver.target;
}
static int SoulweaverCheckSwap(PlayState* play,Player* p,Vec3f* dest) {
    int stationary=LuminaryLength(LuminaryDelta(p->actor.world.pos,sSoulweaver.swapOrigin))<=12.0f;
    /* Reject starting on scene-exit, damaging, soft or moving ground too.
     * Following/placement never alters the player position. */
    int valid=stationary && LuminaryGrounded(p) &&
        LuminarySafePoly(play,p->actor.floorPoly,p->actor.floorBgId) &&
        SoulweaverValidate(play,p,sSoulweaver.swapTarget,dest,1,1);
    return SoulweaverCanSwap(sSoulweaver.stationed && sSoulweaver.echoValid,
        sSoulweaver.room==play->roomCtx.curRoom.num,valid,stationary,
        !sSoulweaver.firstPerson,1);
}
static void SoulweaverCommitSwap(PlayState* play,Player* p,Vec3f dest) {
    extern void SwitchHook_ShiftActorColliders(PlayState*,Actor*,Vec3f*);
    Vec3f source=p->actor.world.pos;
    Vec3f delta=LuminaryDelta(dest,source);
    SwitchHook_ShiftActorColliders(play,&p->actor,&delta);
    p->actor.world.pos=p->actor.prevPos=dest;
    p->actor.velocity=(Vec3f){0,0,0};
#ifdef HYDRO_HOST_MM
    p->actor.speed=0;
#else
    p->actor.speedXZ=0;
#endif
    p->fallDistance=0;
    p->fallStartHeight=(s16)dest.y;
    sSoulweaver.echo=source;
    sSoulweaver.echoValid=1;
    sSoulweaver.swapCommitted=1;
    source.y+=Player_GetHeight(p)*0.62f;
    dest.y+=Player_GetHeight(p)*0.62f;
    SoundSource_PlaySfxAtFixedWorldPos(play,&source,24,NA_SE_PL_MAGIC_SOUL_NORMAL);
    SoundSource_PlaySfxAtFixedWorldPos(play,&dest,30,NA_SE_EV_LINK_WARP_IN);
}
static int SoulweaverEchoTarget(Player* p,Vec3f* target,s16* yaw,u8* opacity) {
    if (!SoulweaverBodyReady(p) || !sSoulweaver.echoValid || sSoulweaver.firstPerson) return 0;
    *target=sSoulweaver.echo;
    *yaw=sSoulweaver.echoYaw;
    int fade=SoulweaverBodyOpacity(p);
    if(sSoulweaver.actions.phase==SOUL_ACTIVATE)
        fade=255*(sSoulweaver.actions.ticks-SOUL_ACTIVATE_TICKS/2)/(SOUL_ACTIVATE_TICKS/2);
    *opacity=(u8)(SOUL_ECHO_ALPHA*fade/255);
    return *opacity != 0;
}
static void SoulweaverFire(PlayState* play,Player* p,int charged) {
    Vec3f source=p->actor.world.pos;
    const f32 h=Player_GetHeight(p);
    Vec3f dir={Math_SinS(p->actor.shape.rot.y),0,Math_CosS(p->actor.shape.rot.y)};
    source.y+=h*0.65f;
    /* Both palms aim at the same enemy or facing-direction point; independent
     * wall checks and hit lifetimes prevent any attack from passing through
     * an obstruction. A hidden/invalid echo gets no projectile. */
    Vec3f aim=LuminaryAdd(source,dir,charged?230.0f:175.0f);
    if (p->focusActor && (p->focusActor->category==ACTORCAT_ENEMY || p->focusActor->category==ACTORCAT_BOSS))
        aim=p->focusActor->focus.pos;
    for(int i=0;i<SOUL_BOLT_COUNT;++i) {
        SoulweaverBolt* bolt=&sSoulweaver.bolts[i];
        if (bolt->life || bolt->registered || (i && !sSoulweaver.echoValid)) continue;
        if(i) {
            Vec3f checked;
            if(!SoulweaverValidate(play,p,sSoulweaver.echo,&checked,1,sSoulweaver.stationed))continue;
            sSoulweaver.echo=checked;
        }
        bolt->pos=i?sSoulweaver.echo:source;
        if(i)bolt->pos.y+=h*0.65f;
        bolt->prev=bolt->pos;
        bolt->direction=LuminaryNormalize(LuminaryDelta(aim,bolt->pos),dir);
        bolt->charged=charged;
        bolt->life=charged?10:8;
        /* Sound follows each actual validated projectile origin, including the
         * distant echo. A skipped/busy/invalid bolt cannot generate ghost audio. */
        SoundSource_PlaySfxAtFixedWorldPos(play,&bolt->pos,charged?26:20,
            charged?NA_SE_PL_MAGIC_SOUL_FLASH:NA_SE_PL_MAGIC_SOUL_BALL);
    }
}
static void SoulweaverTickBolts(PlayState* play,Player* p,int allowed) {
    for(int i=0;i<SOUL_BOLT_COUNT;++i) {
        SoulweaverBolt* bolt=&sSoulweaver.bolts[i];
        if(bolt->registered) {
            if(bolt->hit.base.atFlags&(AT_HIT|AT_BOUNCED))bolt->life=0;
            bolt->hit.base.atFlags&=~AT_ON;
            bolt->registered=0;
        }
        if(!allowed)bolt->life=0;
        if(!bolt->life)continue;
        const int radius=bolt->charged?12:9, damage=bolt->charged?4:2;
        const f32 distance=bolt->charged?24.0f:18.0f;
        Vec3f next=LuminaryAdd(bolt->pos,bolt->direction,distance);
        Vec3f center=LuminaryAdd(bolt->pos,bolt->direction,distance*0.5f);
        /* Entire collision volume must be free; no through-wall hit on
         * an adjacent actor and no out-of-range signed-coordinate cast. */
        if(!LuminaryLineClear(play,bolt->pos,next) ||
           BgCheck_SphVsFirstPoly(&play->colCtx,&center,radius*1.42f) ||
           fabsf(center.x)>32740.0f || fabsf(center.y)>32740.0f || fabsf(center.z)>32740.0f) {
            bolt->life=0; continue;
        }
#ifdef HYDRO_HOST_MM
        ColliderCylinderInit init={
            {COL_MATERIAL_NONE,AT_ON|AT_TYPE_PLAYER,AC_NONE,OC1_NONE,OC2_NONE,COLSHAPE_CYLINDER},
            {ELEM_MATERIAL_UNK2,{DMG_SWORD,0,damage},{0,0,0},ATELEM_ON|ATELEM_SFX_NORMAL,ACELEM_NONE,OCELEM_NONE},
            {radius,radius*2,0,{0,0,0}}
        };
        Collider_InitAndSetCylinder(play,&bolt->hit,&p->actor,&init);
#else
        ColliderCylinderInit init={
            {COLTYPE_NONE,AT_ON|AT_TYPE_PLAYER,AC_NONE,OC1_NONE,OC2_NONE,COLSHAPE_CYLINDER},
            {ELEMTYPE_UNK1,{DMG_SLASH_KOKIRI|DMG_FIXED_DAMAGE,0,damage},{0,0,0},TOUCH_ON,BUMP_NONE,OCELEM_NONE},
            {radius,radius*2,0,{0,0,0}}
        };
        Collider_InitCylinder(play,&bolt->hit);
        Collider_SetCylinder(play,&bolt->hit,&p->actor,&init);
#endif
        bolt->hit.dim.pos.x=(s16)center.x;
        bolt->hit.dim.pos.y=(s16)(center.y-radius);
        bolt->hit.dim.pos.z=(s16)center.z;
        CollisionCheck_SetAT(play,&play->colChkCtx,&bolt->hit.base);
        bolt->registered=1;
        bolt->prev=bolt->pos;
        bolt->pos=next;
        --bolt->life;
    }
}
static void SoulweaverEchoAudio(PlayState* play,Player* p,Vec3f echo,u16 id) {
    echo.y+=Player_GetHeight(p)*0.62f;
    SoundSource_PlaySfxAtFixedWorldPos(play,&echo,24,id);
}
static void SoulweaverSustainAudio(PlayState* play,Player* p,int castAllowed) {
    SoulweaverActions* a=&sSoulweaver.actions;
    const f32 h=Player_GetHeight(p)*0.62f;
    Vec3f body=p->actor.world.pos,echo=sSoulweaver.echo;
    body.y+=h;echo.y+=h;
    if(castAllowed && SoulweaverBodyReady(p) && sSoulweaver.echoValid && !sSoulweaver.echoManifested) {
        sSoulweaver.echoManifested=1;
        SoundSource_PlaySfxAtFixedWorldPos(play,&echo,24,NA_SE_PL_MAGIC_SOUL_NORMAL);
    }
    if(castAllowed && a->phase==SOUL_CHARGE && a->ticks>3) {
        /* Tap shots are quiet until release. Held soul energy gains a more
         * focused timbre at the fully charged threshold. */
        u16 id=a->ticks>=SOUL_CHARGE_TICKS?NA_SE_PL_MAGIC_SOUL_FLASH:NA_SE_PL_MAGIC_SOUL_NORMAL;
        MedallionLoop_Update(play,&sSoulweaver.bodyLoop,&body,id,0.44f);
        if(sSoulweaver.echoValid) MedallionLoop_Update(play,&sSoulweaver.echoLoop,&echo,id,0.30f);
        else MedallionLoop_Stop(&sSoulweaver.echoLoop);
    } else if(castAllowed && a->phase==SOUL_SWAP && a->ticks<12) {
        /* Move two stable voice positions along the same crossed-wisp paths as
         * the native swap animation, not along the already teleported actor. */
        f32 t=(a->ticks-2.0f)/10.0f;
        if(t<0)t=0;
        Vec3f delta=LuminaryDelta(sSoulweaver.swapTarget,sSoulweaver.swapOrigin);
        body=LuminaryAdd(sSoulweaver.swapOrigin,delta,t);
        echo=LuminaryAdd(sSoulweaver.swapOrigin,delta,1.0f-t);
        f32 arc=Math_SinS((s16)(t*0x8000));
        body.y+=h+arc*h*0.5f;echo.y+=h-arc*h*0.35f;
        MedallionLoop_Update(play,&sSoulweaver.bodyLoop,&body,NA_SE_EV_LINK_WARP_OUT,0.44f);
        MedallionLoop_Update(play,&sSoulweaver.echoLoop,&echo,NA_SE_EV_LINK_WARP_OUT,0.32f);
    } else {
        MedallionLoop_Stop(&sSoulweaver.bodyLoop);
        MedallionLoop_Stop(&sSoulweaver.echoLoop);
    }
}
static void SoulweaverFilter(Input* pad,u32 mask) {
    sSoulweaver.filtered=1;
    sSoulweaver.filteredMask=mask;
    sSoulweaver.savedCur=pad->cur.button;
    sSoulweaver.savedPress=pad->press.button;
    sSoulweaver.savedRel=pad->rel.button;
    pad->cur.button&=~mask; pad->press.button&=~mask; pad->rel.button&=~mask;
}
static void SoulweaverBeginInput(PlayState* play,Player* p) {
    if(p!=GET_PLAYER(play)||sSoulweaver.owner!=p)return;
    if(sSoulweaver.play!=play||!SoulweaverActive(p)||(p->stateFlags1&PLAYER_STATE1_DEAD)||
       play->transitionTrigger!=TRANS_TRIGGER_OFF||play->transitionMode!=TRANS_MODE_OFF||
       sSoulweaver.room!=play->roomCtx.curRoom.num) {
        SoulweaverReset(p);return;
    }
    Input* pad=&play->state.input[0];
    int allowed=HydroControls(play,p);
    sSoulweaver.firstPerson=HydroFirstPerson(play);
    u32 exitButton=0;
    if(allowed&&!(pad->cur.button&BTN_L)) {
#ifdef HYDRO_HOST_MM
        for(int i=1;i<4;++i)if((pad->press.button&sPlayerItemButtons[i])&&
            Player_GetItemOnButton(play,p,(EquipSlot)i)==ITEM_MEDALLION_SPIRIT)exitButton|=sPlayerItemButtons[i];
        if(CVarGetInteger("gEnhancements.Dpad.DpadEquips",0))
            for(int i=0;i<4;++i)if((pad->press.button&sDpadItemButtons[i])&&
                Player_Dpad_GetItemOnButton(play,p,(DpadEquipSlot)i)==ITEM_MEDALLION_SPIRIT)exitButton|=sDpadItemButtons[i];
#else
        const u16 buttons[]={BTN_B,BTN_CLEFT,BTN_CDOWN,BTN_CRIGHT,BTN_DUP,BTN_DDOWN,BTN_DLEFT,BTN_DRIGHT};
        for(int i=1;i<8;++i)if((pad->press.button&buttons[i])&&Player_GetItemOnButton(play,i)==ITEM_MEDALLION_SPIRIT)
            exitButton|=buttons[i];
#endif
    }
    if(exitButton){Player_PlaySfx(p,NA_SE_OC_SECRET_WARP_OUT);SoulweaverReset(p);SoulweaverFilter(pad,exitButton|BTN_B|BTN_R);return;}
    int interrupted=(play->state.frames-sSoulweaver.lastFrame>1) ||
        LuminaryHealth()<sSoulweaver.health || (p->cylinder.base.acFlags&AC_HIT);
    sSoulweaver.lastFrame=play->state.frames;sSoulweaver.health=LuminaryHealth();
    int castAllowed=allowed&&!interrupted&&!sSoulweaver.firstPerson&&!(pad->cur.button&BTN_L);
    int wasSwap=sSoulweaver.actions.phase==SOUL_SWAP;
    if(castAllowed&&!wasSwap) {
        Vec3f checked;
        /* The tether is bounded and line of sight/load-room validity is
         * maintained each native update. Invalid anchors safely recall. */
        if(sSoulweaver.stationed) {
            if(SoulweaverVisualPoint(play,p,sSoulweaver.echo,&checked,1)) {
                sSoulweaver.echo=checked;sSoulweaver.echoValid=1;
            } else sSoulweaver.stationed=sSoulweaver.echoValid=0;
        }
        if(!sSoulweaver.stationed)SoulweaverFollow(play,p);
        sSoulweaver.echoYaw=p->actor.shape.rot.y;
        if(p->focusActor && (p->focusActor->category==ACTORCAT_ENEMY||p->focusActor->category==ACTORCAT_BOSS))
            sSoulweaver.echoYaw=Math_Vec3f_Yaw(&sSoulweaver.echo,&p->focusActor->focus.pos);
    }
    unsigned event=SoulweaverActions_Tick(&sSoulweaver.actions,castAllowed,
        !!(pad->cur.button&BTN_B),!!(pad->press.button&BTN_B),!!(pad->rel.button&BTN_B),
        !!(pad->cur.button&BTN_R),!!(pad->press.button&BTN_R),!!(pad->rel.button&BTN_R),
        sSoulweaver.stationed&&sSoulweaver.echoValid);
    if(!castAllowed){sSoulweaver.targetValid=0;sSoulweaver.echoValid=0;SoulweaverStopBolts();}
    if(sSoulweaver.actions.phase==SOUL_AIM)SoulweaverAim(play,p);
    if(event==SOUL_RECALL){
        if(sSoulweaver.stationed && sSoulweaver.echoValid)
            SoulweaverEchoAudio(play,p,sSoulweaver.echo,NA_SE_OC_SECRET_WARP_OUT);
        sSoulweaver.stationed=0;SoulweaverFollow(play,p);
    }
    if(event==SOUL_PLACE) {
        Vec3f target;
        if(sSoulweaver.targetValid&&SoulweaverValidate(play,p,sSoulweaver.target,&target,1,1)){
            sSoulweaver.echo=target;sSoulweaver.stationed=sSoulweaver.echoValid=sSoulweaver.echoManifested=1;
            SoulweaverEchoAudio(play,p,target,NA_SE_PL_MAGIC_SOUL_NORMAL);
        }else LuminaryError();
    }
    if(event==SOUL_START_SWAP) {
        Vec3f dest;sSoulweaver.swapOrigin=p->actor.world.pos;sSoulweaver.swapTarget=sSoulweaver.echo;
        sSoulweaver.swapCommitted=0;
        if(!SoulweaverCheckSwap(play,p,&dest)){SoulweaverActions_Recover(&sSoulweaver.actions);LuminaryError();}
        else SoulweaverStopBolts();
    }
    if(sSoulweaver.actions.phase==SOUL_SWAP&&!sSoulweaver.swapCommitted) {
        Vec3f dest;
        if(!SoulweaverCheckSwap(play,p,&dest)){SoulweaverActions_Recover(&sSoulweaver.actions);LuminaryError();}
        else if(event==SOUL_COMMIT_SWAP)SoulweaverCommitSwap(play,p,dest);
    }
    if(sSoulweaver.actions.phase!=SOUL_AIM)sSoulweaver.targetValid=0;
    if(event==SOUL_FIRE || event==SOUL_FIRE_CHARGED)SoulweaverFire(play,p,event==SOUL_FIRE_CHARGED);
    SoulweaverTickBolts(play,p,castAllowed&&sSoulweaver.actions.phase!=SOUL_SWAP);
    SoulweaverSustainAudio(play,p,castAllowed);
    /* Do not intercept A, Z, context or L elemental priming. Native third-
     * person form owns B/R only, including when a cast is interrupted. */
    if(allowed&&!(pad->cur.button&BTN_L))SoulweaverFilter(pad,BTN_B|BTN_R);
}
static void SoulweaverEndInput(PlayState* play,Player* p) {
    if(!sSoulweaver.filtered||p!=GET_PLAYER(play))return;
    Input* pad=&play->state.input[0];
    pad->cur.button=(pad->cur.button&~sSoulweaver.filteredMask)|(sSoulweaver.savedCur&sSoulweaver.filteredMask);
    pad->press.button=(pad->press.button&~sSoulweaver.filteredMask)|(sSoulweaver.savedPress&sSoulweaver.filteredMask);
    pad->rel.button=(pad->rel.button&~sSoulweaver.filteredMask)|(sSoulweaver.savedRel&sSoulweaver.filteredMask);
    sSoulweaver.filtered=0;
}
void Soulweaver_PoseArm(Player* p,int limb,Vec3s* rot) {
    if(!SoulweaverActive(p)||sSoulweaver.firstPerson)return;
#ifdef HYDRO_HOST_MM
    int left=limb==PLAYER_LIMB_LEFT_SHOULDER||limb==PLAYER_LIMB_LEFT_FOREARM;
    int right=limb==PLAYER_LIMB_RIGHT_SHOULDER||limb==PLAYER_LIMB_RIGHT_FOREARM;
    int shoulder=limb==PLAYER_LIMB_LEFT_SHOULDER||limb==PLAYER_LIMB_RIGHT_SHOULDER;
#else
    int left=limb==PLAYER_LIMB_L_SHOULDER||limb==PLAYER_LIMB_L_FOREARM;
    int right=limb==PLAYER_LIMB_R_SHOULDER||limb==PLAYER_LIMB_R_FOREARM;
    int shoulder=limb==PLAYER_LIMB_L_SHOULDER||limb==PLAYER_LIMB_R_SHOULDER;
#endif
    if(!(left||right))return; /* No wrist mutation. */
    SoulweaverActions* a=&sSoulweaver.actions;
    f32 weight=0.0f, extended=0.0f;
    switch(a->phase) {
        case SOUL_ACTIVATE:weight=Math_SinS((s16)(a->ticks*0x8000/SOUL_ACTIVATE_TICKS));break;
        case SOUL_SWAP:weight=Math_SinS((s16)(a->ticks*0x8000/SOUL_SWAP_TICKS));break;
        case SOUL_CHARGE:weight=0.45f+0.55f*LuminarySmooth(a->ticks/(f32)SOUL_CHARGE_TICKS);break;
        case SOUL_AIM:if(!right)return; weight=LuminarySmooth(a->ticks/5.0f);extended=1;break;
        case SOUL_RECOVER:
            if((a->alternateHand && !right)||(!a->alternateHand && !left))return;
            weight=1.0f-LuminarySmooth(a->ticks/(f32)SOUL_RECOVERY_TICKS);extended=1;break;
    }
    rot->z+=(s16)((left?1:-1)*weight*(shoulder?0x0C00+0x0800*extended:0x1200-0x0A00*extended));
    if(shoulder)rot->x+=(s16)(weight*(0x0600+0x0800*extended));
}

/* Lightweight original native ribbons. Ten longitudinal samples, three
 * transverse vertices and feathered alpha; no scene captures or new textures. */
static const u8 sSoulDrawKeys[24]={0};
static const u8 sSoulLavender[3]={211,155,255};
static const u8 sSoulAmber[3]={255,146,57};
static Vec3f SoulweaverCurve(Vec3f a,Vec3f b,f32 u,f32 arc,f32 lateral,f32 wave,s16 phase) {
    Vec3f d=LuminaryDelta(b,a);
    Vec3f side=LuminaryNormalize((Vec3f){d.z,0,-d.x},(Vec3f){1,0,0});
    f32 bell=Math_SinS((s16)(s32)(u*0x8000));
    Vec3f pos=LuminaryAdd(a,d,u);
    pos.y+=bell*(arc+wave*Math_SinS((s16)(s32)(phase+u*0x18000)));
    return LuminaryAdd(pos,side,bell*(lateral+wave*0.55f*Math_CosS((s16)(s32)(phase+u*0x16000))));
}
static void SoulweaverRibbon(PlayState* play,Gfx** dl,Vec3f a,Vec3f b,f32 start,f32 end,
                            f32 width,f32 arc,f32 lateral,f32 wave,s16 phase,const u8* rgb,u8 alpha,int key) {
    if(end-start<0.01f||width<0.1f||!alpha)return;
    Vtx* v=LuminaryAllocVtx(play->state.gfxCtx,30);
    if(!v)return;
    Vec3f camera=Play_GetCamera(play,CAM_ID_MAIN)->eye;
    for(int i=0;i<10;++i) {
        f32 t=i/9.0f,u=start+(end-start)*t;
        f32 bell=Math_SinS((s16)(s32)(t*0x8000));
        f32 taper=0.08f+0.92f*bell*(0.6f+0.4f*t);
        Vec3f pos=SoulweaverCurve(a,b,u,arc,lateral,wave,phase);
        f32 prev=u>0.01f?u-0.01f:0.0f,next=u<0.99f?u+0.01f:1.0f;
        Vec3f tangent=LuminaryDelta(SoulweaverCurve(a,b,next,arc,lateral,wave,phase),
                                    SoulweaverCurve(a,b,prev,arc,lateral,wave,phase));
        Vec3f view=LuminaryDelta(camera,pos);
        Vec3f side=LuminaryNormalize((Vec3f){tangent.y*view.z-tangent.z*view.y,
            tangent.z*view.x-tangent.x*view.z,tangent.x*view.y-tangent.y*view.x},(Vec3f){1,0,0});
        for(int lane=0;lane<3;++lane) {
            Vec3f local=LuminaryDelta(LuminaryAdd(pos,side,(lane-1)*width*taper),a);
            u8 opacity=lane==1?(u8)(alpha*bell):0;
            v[i*3+lane]=(Vtx)VTX((s16)local.x,(s16)local.y,(s16)local.z,0,0,rgb[0],rgb[1],rgb[2],opacity);
        }
    }
    FrameInterpolation_RecordOpenChild(&sSoulDrawKeys[key],0);
    Matrix_Translate(a.x,a.y,a.z,MTXMODE_NEW);
    if(LuminaryMatrix(play,dl)) {
        gSPVertex((*dl)++,(uintptr_t)v,30,0);
        for(int i=0;i<9;++i)for(int lane=0;lane<2;++lane){
            int k=i*3+lane;
            gSP2Triangles((*dl)++,k,k+1,k+4,0,k,k+4,k+3,0);
        }
        gSPPopMatrix((*dl)++,G_MTX_MODELVIEW);
    }
    FrameInterpolation_RecordCloseChild();
}
static void SoulweaverDraw(PlayState* play,Player* p,int localBody) {
    if(!localBody||!SoulweaverActive(p)||p!=GET_PLAYER(play)||sSoulweaver.firstPerson||p->actor.scale.y<=0.0f)return;
    GraphicsContext* gfxCtx=play->state.gfxCtx;
    /* The duplicate and normal body have priority over cosmetic FX. */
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
    SoulweaverActions* a=&sSoulweaver.actions;
    s16 phase=(s16)(play->gameplayFrames*0x970);
    f32 h=Player_GetHeight(p);
    Vec3f body=p->actor.world.pos;body.y+=h*0.62f;
    Vec3f echo=sSoulweaver.echo;echo.y+=h*0.62f;
    if(a->phase==SOUL_ACTIVATE) {
        f32 fade=Math_SinS((s16)(a->ticks*0x8000/SOUL_ACTIVATE_TICKS));
        Vec3f base=p->actor.world.pos,top=base;top.y+=h*1.12f;
        for(int i=0;i<3;++i)
            SoulweaverRibbon(play,&POLY_XLU_DISP,base,top,0,1,4.0f,0,10.0f*(i-1),7.0f,
                             phase+i*0x5555,sSoulLavender,(u8)(210*fade),i);
    }
    if(sSoulweaver.echoValid&&SoulweaverBodyReady(p)&&a->phase!=SOUL_SWAP) {
        SoulweaverRibbon(play,&POLY_XLU_DISP,body,echo,0,1,1.8f,3.0f,4.0f,1.3f,
                         phase,sSoulAmber,115,3);
    }
    if(a->phase==SOUL_AIM&&a->ticks>=SOUL_PLACE_HOLD_TICKS)
        LuminaryRing(play,&POLY_XLU_DISP,sSoulweaver.marker,h*0.32f,sSoulweaver.targetValid,17,200);
    if(a->phase==SOUL_CHARGE) {
        f32 charge=a->ticks/(f32)SOUL_CHARGE_TICKS;
        Vec3f dir={Math_SinS(p->actor.shape.rot.y),0,Math_CosS(p->actor.shape.rot.y)};
        Vec3f center=LuminaryAdd(body,dir,h*0.35f);
        for(int i=0;i<2;++i) {
            Vec3f src=center;
            if(i) {if(!sSoulweaver.echoValid)break;src=LuminaryAdd(echo,dir,h*0.35f);}
            Vec3f top=src;top.y+=h*0.16f;
            Vec3f bottom=src;bottom.y-=h*0.16f;
            SoulweaverRibbon(play,&POLY_XLU_DISP,bottom,top,0,1,3.0f+3.0f*charge,0,6.0f,3.0f,
                phase+i*0x4000,i?sSoulAmber:sSoulLavender,190,4+i);
        }
    }
    for(int i=0;i<SOUL_BOLT_COUNT;++i) {
        SoulweaverBolt* bolt=&sSoulweaver.bolts[i];
        if(!bolt->life&&!bolt->registered)continue;
        SoulweaverRibbon(play,&POLY_XLU_DISP,bolt->prev,bolt->pos,0,1,
            bolt->charged?8.0f:5.0f,2.0f,0,1.4f,phase,i?sSoulAmber:sSoulLavender,240,6+i);
    }
    if(a->phase==SOUL_SWAP) {
        Vec3f start=sSoulweaver.swapOrigin,end=sSoulweaver.swapTarget;
        start.y+=h*0.62f;end.y+=h*0.62f;
        /* Both wisps progress across the original endpoints, on separate
         * raised/lowered curves. The tail follows the leading tip through its
         * destination and naturally tapers; no glowing spherical head. */
        f32 travel=(a->ticks-2.0f)/10.0f;
        for(int role=0;role<2;++role)for(int strand=0;strand<3;++strand) {
            f32 front=travel-strand*0.045f,back=front-(strand?0.55f:0.46f);
            if(front<=0||back>=1)continue;
            f32 u0=back<0?0:back,u1=front>1?1:front;
            f32 width=(strand?2.2f:7.8f)*(h/50.0f);
            SoulweaverRibbon(play,&POLY_XLU_DISP,role?end:start,role?start:end,u0,u1,width,
                role?-h*0.23f:h*0.31f,(strand-1)*4.5f,3.5f,phase+strand*0x3900,
                role?sSoulAmber:sSoulLavender,strand?140:235,8+role*3+strand);
        }
        SoulweaverRibbon(play,&POLY_XLU_DISP,start,end,0,1,1.4f,3.0f,0,0.7f,phase,sSoulAmber,75,14);
    }
    Matrix_Pop();
#ifdef HYDRO_HOST_MM
    Gfx_SetupDL25_Xlu(gfxCtx);
#else
    Gfx_SetupDL_25Xlu(gfxCtx);
#endif
    CLOSE_DISPS(gfxCtx);
}
#undef SOUL_REACH
#undef SOUL_ECHO_ALPHA
#undef SOUL_BOLT_COUNT
