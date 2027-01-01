/* Private to the two native player translation units. Include after HydromancerPlayer.inc. */
#include "combo/gameplay/luminary/LuminaryActions.h"
#define LUMINARY_REACH 240.0f
#define LUMINARY_DART_SPEED 40.0f
#define LUMINARY_LANCE_SPEED 40.0f
#define LUMINARY_LANCE_RADIUS 20

static struct {
    PlayState* play;
    Player* owner;
    LuminaryActions actions;
    ColliderCylinder lance;
    MedallionLoop actionLoop;
    Vec3f beamImpact;
    u8 beamWallHit, impactPlayed;
    Vec3f target, marker, dart, launchPos, beamOrigin, beamEnd, beamDir, beamLimit;
    f32 beamTravel, beamRange;
    u32 savedCur, savedPress, savedRel, filteredMask, lastFrame;
    s32 health;
    u8 active, filtered, valid, firstPerson, dartTicks, lanceRegistered, lanceStopped, arrival, anchorRecover;
    s32 room;
} sLuminary;

static int LuminaryHealth(void) {
#ifdef HYDRO_HOST_MM
    return gSaveContext.save.saveInfo.playerData.health;
#else
    return gSaveContext.health;
#endif
}
static int LuminaryOwned(void) {
#ifdef HYDRO_HOST_MM
    return (Nei_Save()->ootQuestItems & (1u << OOT_QUEST_MEDALLION_LIGHT)) != 0;
#else
    return CHECK_QUEST_ITEM(QUEST_MEDALLION_LIGHT) != 0;
#endif
}
static int LuminaryActive(Player* p) {
    return sLuminary.active && sLuminary.owner == p && HydroEnabled() && LuminaryOwned() && HydroHuman(p);
}
static int LuminaryBodyReady(Player* p) {
    return LuminaryActive(p) &&
           (sLuminary.actions.phase != LUMINARY_ACTIVATE || sLuminary.actions.ticks >= LUMINARY_ACTIVATE_TICKS / 2);
}
static void LuminaryReset(Player* p) {
    if (sLuminary.owner != p) return;
    MedallionLoop_Stop(&sLuminary.actionLoop);
    sLuminary.active = sLuminary.valid = sLuminary.dartTicks = sLuminary.arrival = 0;
    sLuminary.lance.base.atFlags &= ~AT_ON;
    sLuminary.lanceStopped = 1;
    sLuminary.lanceRegistered = 0;
    sLuminary.owner = NULL;
    sLuminary.play = NULL;
    LuminaryActions_Cancel(&sLuminary.actions);
}
static void LuminaryError(void) {
#ifdef HYDRO_HOST_MM
    Audio_PlaySfx(NA_SE_SY_ERROR);
#else
    Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
#endif
}
static int LuminaryUseItem(PlayState* play, Player* p, s32 item) {
    if (p != GET_PLAYER(play) || !HydroEnabled() || (play->state.input[0].cur.button & BTN_L)) return 0;
    if (item != ITEM_MEDALLION_LIGHT) {
        if (sMedallionExplicitItemUse && item != ITEM_NONE && LuminaryActive(p))
            LuminaryReset(p);
        return 0;
    }
    if (LuminaryActive(p)) {
        Player_PlaySfx(p, NA_SE_EV_GREAT_FAIRY_VANISH);
        LuminaryReset(p);
        return 1;
    }
    /* Alternative mode must not fall through to the original Light spell. */
    if (!LuminaryOwned() || !HydroControls(play, p) || !ItemMagic_HasEnough(play, LUMINARY_ENTRY_COST)) {
        LuminaryError();
        return 1;
    }
    PyrebornReset(p);
    HydroReset(p);
    ItemMagic_Consume(play, LUMINARY_ENTRY_COST);
    sLuminary.play = play;
    sLuminary.owner = p;
    sLuminary.room = play->roomCtx.curRoom.num;
    sLuminary.active = 1;
    sLuminary.dartTicks = sLuminary.arrival = sLuminary.firstPerson = sLuminary.valid = sLuminary.anchorRecover = 0;
    sLuminary.lastFrame=play->state.frames;
    sLuminary.health=LuminaryHealth();
    sLuminary.lanceRegistered = 0;
    sLuminary.lanceStopped = 1;
    LuminaryActions_Enter(&sLuminary.actions);
    Player_PlaySfx(p, NA_SE_EV_GREAT_FAIRY_APPEAR);
    Player_UseItem(play, p, ITEM_NONE);
    return 1;
}
static Vec3f LuminaryAdd(Vec3f pos, Vec3f dir, f32 d) {
    return (Vec3f){pos.x + d * dir.x, pos.y + d * dir.y, pos.z + d * dir.z};
}
static Vec3f LuminaryDelta(Vec3f a, Vec3f b) {
    return (Vec3f){a.x - b.x, a.y - b.y, a.z - b.z};
}
static f32 LuminaryLength(Vec3f v) {
    return sqrtf(v.x*v.x + v.y*v.y + v.z*v.z);
}
static Vec3f LuminaryNormalize(Vec3f v, Vec3f fallback) {
    f32 len = LuminaryLength(v);
    return len > 0.01f ? (Vec3f){v.x/len,v.y/len,v.z/len} : fallback;
}
static f32 LuminarySegmentDistance(Vec3f q, Vec3f a, Vec3f b) {
    Vec3f d = LuminaryDelta(b,a), p = LuminaryDelta(q,a);
    f32 denom = d.x*d.x + d.y*d.y + d.z*d.z;
    f32 t = denom > 0.01f ? (d.x*p.x+d.y*p.y+d.z*p.z)/denom : 0.0f;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return LuminaryLength(LuminaryDelta(q, LuminaryAdd(a,d,t)));
}
static int LuminaryLineClear(PlayState* play, Vec3f a, Vec3f b) {
    Vec3f hit;
    CollisionPoly* poly;
    s32 bgId;
    /* Include walls, floors, ceilings and backfaces. Dynamic geometry also blocks. */
    return !BgCheck_EntityLineTest1(&play->colCtx,&a,&b,&hit,&poly,1,1,1,0,&bgId);
}
static int LuminaryDoorClear(PlayState* play, Vec3f a, Vec3f b) {
    /* Static collision alone cannot identify an open room-load plane. Reject any
     * cast near an explicit transition entry, regardless of the door's state. */
#ifdef HYDRO_HOST_MM
    int count = play->transitionActors.count;
    TransitionActorEntry* list = play->transitionActors.list;
#else
    int count = play->transiActorCtx.numActors;
    TransitionActorEntry* list = play->transiActorCtx.list;
#endif
    if (count && !list) return 0;
    for (int i=0;i<count;++i) {
        Vec3f pos = { list[i].pos.x, list[i].pos.y, list[i].pos.z };
        if (LuminarySegmentDistance(pos,a,b) < 90.0f) return 0;
    }
    return 1;
}
static int LuminaryGrounded(Player* p) {
    return (p->actor.bgCheckFlags & BGCHECKFLAG_GROUND) &&
           !(p->actor.bgCheckFlags & BGCHECKFLAG_WATER) && p->actor.floorBgId == BGCHECK_SCENE;
}
static int LuminarySafePoly(PlayState* play, CollisionPoly* poly, s32 id) {
    if (!poly || id != BGCHECK_SCENE || poly->normal.y < 28500) return 0;
    if (SurfaceType_GetFloorType(&play->colCtx, poly, id) != 0 ||
        SurfaceType_GetFloorEffect(&play->colCtx, poly, id) != 0 ||
        SurfaceType_GetSceneExitIndex(&play->colCtx, poly, id) != 0 ||
        SurfaceType_IsWallDamage(&play->colCtx, poly, id)) return 0;
#ifdef HYDRO_HOST_MM
    return SurfaceType_GetFloorProperty(&play->colCtx,poly,id) == 0 &&
           !SurfaceType_IsFloorConveyor(&play->colCtx,poly,id) && !SurfaceType_IsSoft(&play->colCtx,poly,id);
#else
    return func_80041EA4(&play->colCtx,poly,id) == 0 && !SurfaceType_IsConveyor(&play->colCtx,poly,id) &&
           !func_80041EC8(&play->colCtx,poly,id);
#endif
}
static f32 LuminaryFloor(PlayState* play, Vec3f start, CollisionPoly** poly, s32* id) {
    *poly = NULL;
    *id = -1;
    return BgCheck_EntityRaycastFloor3(&play->colCtx,poly,id,&start);
}
static int LuminaryDestinationFree(PlayState* play, Player* p, Vec3f target) {
    /* Avoid materializing inside live doors, NPCs, objects/enemies, or boss
     * hurtboxes; for other categories the normal collision checks still apply. */
    const int categories[] = {ACTORCAT_DOOR,ACTORCAT_BG,ACTORCAT_NPC,ACTORCAT_PROP,ACTORCAT_ENEMY,ACTORCAT_BOSS};
    for (unsigned i=0;i<sizeof(categories)/sizeof(categories[0]);++i) {
#ifdef HYDRO_HOST_MM
        Actor* actor = play->actorCtx.actorLists[categories[i]].first;
#else
        Actor* actor = play->actorCtx.actorLists[categories[i]].head;
#endif
        for (;actor;actor=actor->next) {
            if (actor != &p->actor && actor->update &&
                fabsf(actor->world.pos.y-target.y) < Player_GetHeight(p)+30.0f) {
                Vec3f delta = LuminaryDelta(actor->world.pos,target);
                if (delta.x*delta.x + delta.z*delta.z < 36.0f*36.0f) return 0;
            }
        }
    }
    return 1;
}
static int LuminaryValidateTargetContext(PlayState* play, Player* p, Vec3f candidate, Vec3f* out, int exact,
                                        PlayState* ownerPlay, s32 room, int strictRoom, f32 minRange, f32 maxRange) {
    *out = candidate;
    /* No cross-scene, pending room request, previous room still loaded, or
     * in-air/dynamic-platform anchoring. Room transition entry path checked below. */
    if (play != ownerPlay || room != play->roomCtx.curRoom.num ||
        play->roomCtx.curRoom.num < 0 || play->roomCtx.status || play->roomCtx.prevRoom.num >= 0 ||
        !LuminaryGrounded(p) || !HydroControls(play,p)) return 0;
    /* On these engines the static collision header covers ALL rooms, without
     * per-poly room identities. No safe generic point->room proof exists.
     * Fail closed in multi-room scenes rather than jump into an unloaded room.
     * Room support may be expanded with reviewed, explicit room volumes later. */
#ifdef HYDRO_HOST_MM
    if (strictRoom && play->roomList.count != 1) return 0;
#else
    if (strictRoom && play->numRooms != 1) return 0;
#endif
    Vec3f source = p->actor.world.pos;
    const f32 h = Player_GetHeight(p);
    const f32 radius = h * 0.26f > 14.0f ? h * 0.26f : 14.0f;
    Vec3f probe = candidate;
    probe.y = exact ? candidate.y+12.0f : source.y+h*0.7f+8.0f;
    CollisionPoly* floor;
    s32 bgId;
    f32 y = LuminaryFloor(play,probe,&floor,&bgId);
    if (y <= BGCHECK_Y_MIN || !LuminarySafePoly(play,floor,bgId)) return 0;
    out->y = y + 1.0f;
    Vec3f target = *out;
    f32 distance = LuminaryLength(LuminaryDelta(target,source));
    if (distance > maxRange || distance < minRange ||
        target.y-source.y > h*0.7f || source.y-target.y > h*1.2f ||
        (exact && fabsf(target.y-candidate.y) > 2.5f)) return 0;
    /* Reject edge/perch landings by testing the full footprint, not just center. */
    const f32 dirs[4][2]={{1,0},{-1,0},{0,1},{0,-1}};
    for(int i=0;i<4;++i){
        probe = (Vec3f){target.x+radius*dirs[i][0],target.y+10.0f,target.z+radius*dirs[i][1]};
        f32 edgeY = LuminaryFloor(play,probe,&floor,&bgId);
        if (fabsf(edgeY-y)>5.0f || !LuminarySafePoly(play,floor,bgId)) return 0;
    }
    for(int i=0;i<5;++i){
        f32 waterY = target.y;
        WaterBox* water;
        f32 x = target.x, z = target.z;
        if(i){ x += radius*dirs[i-1][0]; z += radius*dirs[i-1][1]; }
        if (WaterBox_GetSurface1(play,&play->colCtx,x,z,&waterY,&water) && waterY>=target.y-3.0f) return 0;
    }
    /* Capsule-like clearance samples plus independent ceiling check. */
    probe=target;
    probe.y+=2.0f;
    f32 ceiling;
    if (BgCheck_EntityCheckCeiling(&play->colCtx,&ceiling,&probe,h+5.0f,&floor,&bgId,&p->actor)) return 0;
    for (int i=0;i<3;++i) {
        probe=target;
        probe.y+=radius+2.0f + i*(h-2.0f*radius)/2.0f;
        if (BgCheck_SphVsFirstPoly(&play->colCtx,&probe,radius)) return 0;
    }
    /* Sweep shoulder, waist and foot-level parallel rays, including room doors. */
    if (!LuminaryDoorClear(play,source,target)) return 0;
    Vec3f dir=LuminaryNormalize(LuminaryDelta(target,source),(Vec3f){0,0,1});
    Vec3f lateral=LuminaryNormalize((Vec3f){dir.z,0,-dir.x},(Vec3f){1,0,0});
    for(int side=-1;side<=1;++side) for(int level=0;level<3;++level) {
        Vec3f a=LuminaryAdd(source,lateral,side*radius);
        Vec3f b=LuminaryAdd(target,lateral,side*radius);
        a.y+=6.0f+level*(h-8.0f)/2.0f;
        b.y+=6.0f+level*(h-8.0f)/2.0f;
        if(!LuminaryLineClear(play,a,b)) return 0;
    }
    return LuminaryLandingAllowed(1,1,1,1,1,1,1,LuminaryDestinationFree(play,p,target),1);
}
static int LuminaryValidateTarget(PlayState* play, Player* p, Vec3f candidate, Vec3f* out, int exact) {
    return LuminaryValidateTargetContext(play,p,candidate,out,exact,sLuminary.play,sLuminary.room,
                                         1,45.0f,LUMINARY_REACH+10.0f);
}
static void LuminaryAimTarget(PlayState* play, Player* p) {
    Vec3f dir={Math_SinS(p->actor.shape.rot.y),0,Math_CosS(p->actor.shape.rot.y)};
    /* Facing controls direction. Camera pitch varies reach without entering a
     * dedicated camera mode, so the projected safe echo remains visible. */
    Camera* cam=Play_GetCamera(play,CAM_ID_MAIN);
    Vec3f camDir=LuminaryNormalize(LuminaryDelta(cam->at,cam->eye),dir);
    f32 reach=225.0f+camDir.y*155.0f;
    if(reach<90.0f) reach=90.0f;
    if(reach>LUMINARY_REACH) reach=LUMINARY_REACH;
    sLuminary.marker=LuminaryAdd(p->actor.world.pos,dir,reach);
    sLuminary.valid=LuminaryValidateTarget(play,p,sLuminary.marker,&sLuminary.target,0);
    if(sLuminary.valid) sLuminary.marker=sLuminary.target;
}
static int LuminaryEchoTarget(Player* p, Vec3f* target) {
    if (!LuminaryActive(p) || sLuminary.actions.phase != LUMINARY_AIM || !sLuminary.valid) return 0;
    *target=sLuminary.target;
    return 1;
}
static void LuminaryFinishWarp(PlayState* play, Player* p, Vec3f target) {
    /* Native player update immediately follows the warp and rebuilds the local
     * collision state. Shift any volumes registered earlier in this same update. */
    extern void SwitchHook_ShiftActorColliders(PlayState*, Actor*, Vec3f*);
    Vec3f delta=LuminaryDelta(target,p->actor.world.pos);
    SwitchHook_ShiftActorColliders(play,&p->actor,&delta);
    p->actor.world.pos=p->actor.prevPos=target;
    p->actor.velocity=(Vec3f){0,0,0};
#ifdef HYDRO_HOST_MM
    p->actor.speed=0;
#else
    p->actor.speedXZ=0;
#endif
    p->fallDistance=0;
    p->fallStartHeight=(s16)target.y;
    sLuminary.arrival=10;
    target.y += Player_GetHeight(p)*0.55f;
    SoundSource_PlaySfxAtFixedWorldPos(play,&target,30,NA_SE_EV_LINK_WARP_IN);
}
static void LuminarySendAnchor(PlayState* play, Player* p) {
    sLuminary.anchorRecover=1;
    Vec3f target;
    if (!sLuminary.valid || !LuminaryValidateTarget(play,p,sLuminary.target,&target,1)) {
        LuminaryError();
        LuminaryActions_FinishAnchor(&sLuminary.actions);
        return;
    }
    sLuminary.target=target;
    sLuminary.launchPos=p->actor.world.pos;
    sLuminary.dart=p->actor.world.pos;
    sLuminary.dart.y+=Player_GetHeight(p)*0.67f;
    sLuminary.dartTicks=12;
    Player_PlaySfx(p,NA_SE_IT_MAGIC_ARROW_SHOT);
}
static void LuminaryTickAnchor(PlayState* play, Player* p) {
    Vec3f revalidated;
    if (!sLuminary.dartTicks || LuminaryLength(LuminaryDelta(p->actor.world.pos,sLuminary.launchPos))>24.0f ||
        !LuminaryValidateTarget(play,p,sLuminary.target,&revalidated,1)) goto cancel;
    --sLuminary.dartTicks;
    Vec3f dest=revalidated;
    dest.y+=Player_GetHeight(p)*0.67f;
    Vec3f remaining=LuminaryDelta(dest,sLuminary.dart);
    f32 distance=LuminaryLength(remaining);
    Vec3f next=distance<=LUMINARY_DART_SPEED ? dest :
                LuminaryAdd(sLuminary.dart,remaining,LUMINARY_DART_SPEED/distance);
    if (!LuminaryLineClear(play,sLuminary.dart,next)) goto cancel;
    sLuminary.dart=next;
    if(distance<=LUMINARY_DART_SPEED) {
        /* Revalidation above uses the identical floor/room/occupancy path. */
        LuminaryFinishWarp(play,p,revalidated);
        sLuminary.dartTicks=0;
        LuminaryActions_FinishAnchor(&sLuminary.actions);
    }
    return;
cancel:
    sLuminary.dartTicks=0;
    LuminaryActions_FinishAnchor(&sLuminary.actions);
    LuminaryError();
}
static Vec3f LuminaryLanceAim(PlayState* play, Player* p, Vec3f* origin) {
    Vec3f dir={Math_SinS(p->actor.shape.rot.y),0,Math_CosS(p->actor.shape.rot.y)};
    *origin=p->actor.world.pos;
    origin->y+=Player_GetHeight(p)*0.67f;
    if(sLuminary.firstPerson){
        Camera* cam=Play_GetCamera(play,CAM_ID_MAIN);
        dir=LuminaryDelta(cam->at,cam->eye);
    }else if(p->focusActor && (p->focusActor->category==ACTORCAT_ENEMY || p->focusActor->category==ACTORCAT_BOSS)){
        dir=LuminaryDelta(p->focusActor->focus.pos,*origin);
    }
    return LuminaryNormalize(dir,(Vec3f){Math_SinS(p->actor.shape.rot.y),0,Math_CosS(p->actor.shape.rot.y)});
}
static void LuminaryFire(PlayState* play, Player* p) {
    sLuminary.anchorRecover=0;
    sLuminary.beamDir=LuminaryLanceAim(play,p,&sLuminary.beamOrigin);
    sLuminary.beamEnd=sLuminary.beamOrigin;
    sLuminary.beamLimit=LuminaryAdd(sLuminary.beamOrigin,sLuminary.beamDir,
                                  LUMINARY_LANCE_SPEED*LUMINARY_DISCHARGE_TICKS);
    CollisionPoly* poly;
    s32 id;
    Vec3f hit;
    sLuminary.beamWallHit=sLuminary.impactPlayed=0;
    if(BgCheck_EntityLineTest1(&play->colCtx,&sLuminary.beamOrigin,&sLuminary.beamLimit,&hit,&poly,1,1,1,0,&id)) {
        sLuminary.beamImpact=hit;
        sLuminary.beamWallHit=1;
        f32 travel=LuminaryLength(LuminaryDelta(hit,sLuminary.beamOrigin));
        sLuminary.beamLimit=LuminaryAdd(sLuminary.beamOrigin,sLuminary.beamDir,travel>2.0f?travel-2.0f:0.0f);
    }
    sLuminary.beamRange=LuminaryLength(LuminaryDelta(sLuminary.beamLimit,sLuminary.beamOrigin));
    sLuminary.beamTravel=0.0f;
    sLuminary.lanceStopped=0;
    Player_PlaySfx(p,NA_SE_IT_SHIELD_REFLECT_MG);
}
/* Exactly one spatial impact, even when a cylinder ricochets near the
 * pre-traced stone endpoint. Never play for an interrupted/canceled cast. */
static void LuminaryLanceImpact(PlayState* play, Vec3f pos) {
    if(sLuminary.impactPlayed)return;
    sLuminary.impactPlayed=1;
    SoundSource_PlaySfxAtFixedWorldPos(play,&pos,26,NA_SE_IT_EXPLOSION_LIGHT);
}
static void LuminaryTickLance(PlayState* play, Player* p, int allowed) {
    if(sLuminary.lanceRegistered){
        if(sLuminary.lance.base.atFlags & (AT_HIT|AT_BOUNCED)) {
            sLuminary.lanceStopped=1;
            if(allowed && (sLuminary.actions.phase==LUMINARY_DISCHARGE ||
                           sLuminary.actions.phase==LUMINARY_RECOVER)) {
                /* Registered cylinder midpoint, not a potentially stale hit actor. */
                Vec3f center={(f32)sLuminary.lance.dim.pos.x,
                              sLuminary.lance.dim.pos.y+sLuminary.lance.dim.height*0.5f,
                              (f32)sLuminary.lance.dim.pos.z};
                LuminaryLanceImpact(play,center);
            }
        } else if(allowed && sLuminary.beamWallHit && sLuminary.beamTravel>=sLuminary.beamRange &&
                  (sLuminary.actions.phase==LUMINARY_DISCHARGE || sLuminary.actions.phase==LUMINARY_RECOVER)) {
            LuminaryLanceImpact(play,sLuminary.beamImpact);
        }
        sLuminary.lance.base.atFlags &= ~AT_ON;
        sLuminary.lanceRegistered=0;
    }
    if(!allowed || sLuminary.actions.phase!=LUMINARY_DISCHARGE || sLuminary.lanceStopped) return;
    f32 next=sLuminary.beamTravel+LUMINARY_LANCE_SPEED;
    if(next>sLuminary.beamRange) next=sLuminary.beamRange;
    f32 segment=next-sLuminary.beamTravel;
    if(segment<1.0f){
        if(sLuminary.beamWallHit)LuminaryLanceImpact(play,sLuminary.beamImpact);
        sLuminary.lanceStopped=1;
        return;
    }
    Vec3f end=LuminaryAdd(sLuminary.beamOrigin,sLuminary.beamDir,next);
    if(!LuminaryLineClear(play,sLuminary.beamEnd,end)){
        LuminaryLanceImpact(play,sLuminary.beamEnd);
        sLuminary.lanceStopped=1;
        return;
    }
    sLuminary.beamEnd=end;
    /* Sweep in bounded segments using one native Light-class AT cylinder.
     * Stop on hit/bounce instead of registering overlapping hits on one target. */
    int radius=(int)(segment*0.5f);
    if(radius>LUMINARY_LANCE_RADIUS)radius=LUMINARY_LANCE_RADIUS;
    if(radius<2)radius=2;
    Vec3f center=LuminaryAdd(sLuminary.beamOrigin,sLuminary.beamDir,sLuminary.beamTravel+segment*0.5f);
    /* Near walls the volume is clamped to the unobstructed centerline segment;
     * also limit it by geometry around the center. */
    if(BgCheck_SphVsFirstPoly(&play->colCtx,&center,(f32)radius*1.12f)) {
        LuminaryLanceImpact(play,center);
        sLuminary.lanceStopped=1;
        return;
    }
#ifdef HYDRO_HOST_MM
    ColliderCylinderInit init={
        {COL_MATERIAL_NONE, AT_ON|AT_TYPE_PLAYER, AC_NONE, OC1_NONE, OC2_NONE, COLSHAPE_CYLINDER},
        {ELEM_MATERIAL_UNK2,{DMG_LIGHT_ARROW,0,4},{0,0,0},ATELEM_ON|ATELEM_SFX_NORMAL,ACELEM_NONE,OCELEM_NONE},
        {radius,radius,0,{0,0,0}}
    };
    Collider_InitAndSetCylinder(play,&sLuminary.lance,&p->actor,&init);
#else
    ColliderCylinderInit init={
        {COLTYPE_NONE,AT_ON|AT_TYPE_PLAYER,AC_NONE,OC1_NONE,OC2_NONE,COLSHAPE_CYLINDER},
        {ELEMTYPE_UNK1,{DMG_MAGIC_LIGHT,0,4},{0,0,0},TOUCH_ON,BUMP_NONE,OCELEM_NONE},
        {radius,radius,0,{0,0,0}}
    };
    Collider_InitCylinder(play,&sLuminary.lance);
    Collider_SetCylinder(play,&sLuminary.lance,&p->actor,&init);
#endif
    sLuminary.lance.dim.pos.x=(s16)center.x;
    sLuminary.lance.dim.pos.y=(s16)(center.y-radius*0.5f);
    sLuminary.lance.dim.pos.z=(s16)center.z;
    CollisionCheck_SetAT(play,&play->colChkCtx,&sLuminary.lance.base);
    sLuminary.lanceRegistered=1;
    sLuminary.beamTravel=next;
}
/* A single repositionable channel follows gathering, beam or flying anchor.
 * Its identity is stable even when the player camera changes. */
static void LuminarySustainAudio(PlayState* play,Player* p,int castAllowed,int wasCharged) {
    LuminaryActions* a=&sLuminary.actions;
    Vec3f pos=p->actor.world.pos;
    pos.y+=Player_GetHeight(p)*0.66f;
    if(castAllowed && LuminaryActions_IsCharging(a)) {
        u16 id=a->phase==LUMINARY_GATHER?NA_SE_EV_LIGHT_GATHER:NA_SE_PL_ARROW_CHARGE_LIGHT;
        if(a->phase==LUMINARY_CHARGED && !wasCharged) Player_PlaySfx(p,NA_SE_SY_SET_LIGHT_ARROW);
        MedallionLoop_Update(play,&sLuminary.actionLoop,&pos,id,0.48f);
    } else if(castAllowed && a->phase==LUMINARY_FLIGHT && sLuminary.dartTicks) {
        MedallionLoop_Update(play,&sLuminary.actionLoop,&sLuminary.dart,NA_SE_EV_GOD_LIGHTBALL_2,0.40f);
    } else if(castAllowed && a->phase==LUMINARY_DISCHARGE && !sLuminary.lanceStopped) {
        MedallionLoop_Update(play,&sLuminary.actionLoop,&sLuminary.beamOrigin,NA_SE_IT_SHIELD_BEAM,0.60f);
    } else {
        MedallionLoop_Stop(&sLuminary.actionLoop);
    }
}
static void LuminaryFilterInput(Input* pad,u32 mask) {
    sLuminary.filtered=1;
    sLuminary.filteredMask=mask;
    sLuminary.savedCur=pad->cur.button;
    sLuminary.savedPress=pad->press.button;
    sLuminary.savedRel=pad->rel.button;
    pad->cur.button&=~mask;
    pad->press.button&=~mask;
    pad->rel.button&=~mask;
}
static void LuminaryBeginInput(PlayState* play, Player* p) {
    if(p!=GET_PLAYER(play)||sLuminary.owner!=p)return;
    if(sLuminary.play!=play||!LuminaryActive(p)||(p->stateFlags1&PLAYER_STATE1_DEAD)||
       play->transitionTrigger!=TRANS_TRIGGER_OFF||play->transitionMode!=TRANS_MODE_OFF){
        LuminaryReset(p);
        return;
    }
    if(sLuminary.room!=play->roomCtx.curRoom.num){
        MedallionLoop_Stop(&sLuminary.actionLoop);
        sLuminary.room=play->roomCtx.curRoom.num;
        LuminaryActions_Cancel(&sLuminary.actions);
        sLuminary.valid=sLuminary.dartTicks=sLuminary.arrival=0;
        sLuminary.lanceStopped=1;
    }
    Input* pad=&play->state.input[0];
    int allowed=HydroControls(play,p);
    sLuminary.firstPerson=HydroFirstPerson(play);
    u32 exitButton=0;
    if(allowed&&!(pad->cur.button&BTN_L)){
#ifdef HYDRO_HOST_MM
        for(int i=1;i<4;++i) if((pad->press.button&sPlayerItemButtons[i])&&
           Player_GetItemOnButton(play,p,(EquipSlot)i)==ITEM_MEDALLION_LIGHT) exitButton|=sPlayerItemButtons[i];
        if(CVarGetInteger("gEnhancements.Dpad.DpadEquips",0))
            for(int i=0;i<4;++i) if((pad->press.button&sDpadItemButtons[i])&&
                Player_Dpad_GetItemOnButton(play,p,(DpadEquipSlot)i)==ITEM_MEDALLION_LIGHT) exitButton|=sDpadItemButtons[i];
#else
        const u16 buttons[]={BTN_B,BTN_CLEFT,BTN_CDOWN,BTN_CRIGHT,BTN_DUP,BTN_DDOWN,BTN_DLEFT,BTN_DRIGHT};
        for(int i=1;i<8;++i) if((pad->press.button&buttons[i])&&Player_GetItemOnButton(play,i)==ITEM_MEDALLION_LIGHT)
            exitButton|=buttons[i];
#endif
    }
    if(exitButton){
        Player_PlaySfx(p,NA_SE_EV_GREAT_FAIRY_VANISH);
        LuminaryReset(p);
        LuminaryFilterInput(pad,exitButton|BTN_B|BTN_R);
        return;
    }
    /* GameState frames advance through pause/menu even if the player is not
     * updated. A skipped native update invalidates the held action. Pending
     * damage is also checked before a warp can move the player out of harm. */
    int interrupted=(play->state.frames-sLuminary.lastFrame>1) ||
                    (LuminaryHealth()<sLuminary.health) ||
                    (p->cylinder.base.acFlags&AC_HIT);
    sLuminary.lastFrame=play->state.frames;
    sLuminary.health=LuminaryHealth();
    if((sLuminary.actions.phase==LUMINARY_CHARGED && !(pad->cur.button&BTN_B) && !(pad->rel.button&BTN_B)) ||
       (sLuminary.actions.phase==LUMINARY_AIM && !(pad->cur.button&BTN_R) && !(pad->rel.button&BTN_R))) interrupted=1;
    int castAllowed=allowed&&!interrupted&&!(pad->cur.button&BTN_L);
    int wasCharged=sLuminary.actions.phase==LUMINARY_CHARGED;
    unsigned events=LuminaryActions_Tick(&sLuminary.actions,castAllowed,sLuminary.firstPerson,
        !!(pad->cur.button&BTN_B),!!(pad->press.button&BTN_B),!!(pad->cur.button&BTN_R),!!(pad->press.button&BTN_R));
    if(sLuminary.actions.phase==LUMINARY_AIM) LuminaryAimTarget(play,p);
    if(events==LUMINARY_SEND_ANCHOR) LuminarySendAnchor(play,p);
    if(sLuminary.actions.phase==LUMINARY_FLIGHT) LuminaryTickAnchor(play,p);
    else sLuminary.dartTicks=0;
    if(events==LUMINARY_FIRE) LuminaryFire(play,p);
    LuminaryTickLance(play,p,castAllowed);
    LuminarySustainAudio(play,p,castAllowed,wasCharged);
    if(sLuminary.actions.phase!=LUMINARY_AIM) sLuminary.valid=0;
    if(sLuminary.arrival) --sLuminary.arrival;
    /* Hide owned controls only from the native player update. L+C/D-pad
     * elemental priming is outside this action state machine. */
    if(allowed && !(pad->cur.button&BTN_L)) LuminaryFilterInput(pad,BTN_B|BTN_R);
}
static void LuminaryEndInput(PlayState* play, Player* p) {
    if(!sLuminary.filtered||p!=GET_PLAYER(play))return;
    Input* pad=&play->state.input[0];
    pad->cur.button=(pad->cur.button&~sLuminary.filteredMask)|(sLuminary.savedCur&sLuminary.filteredMask);
    pad->press.button=(pad->press.button&~sLuminary.filteredMask)|(sLuminary.savedPress&sLuminary.filteredMask);
    pad->rel.button=(pad->rel.button&~sLuminary.filteredMask)|(sLuminary.savedRel&sLuminary.filteredMask);
    sLuminary.filtered=0;
}
static f32 LuminarySmooth(f32 x) {
    if(x<0)x=0;
    if(x>1)x=1;
    return x*x*(3.0f-2.0f*x);
}
void Luminary_PoseArm(Player* p,int limb,Vec3s* rot) {
    if(!LuminaryActive(p)||sLuminary.firstPerson)return;
#ifdef HYDRO_HOST_MM
    int left=limb==PLAYER_LIMB_LEFT_SHOULDER||limb==PLAYER_LIMB_LEFT_FOREARM;
    int right=limb==PLAYER_LIMB_RIGHT_SHOULDER||limb==PLAYER_LIMB_RIGHT_FOREARM;
    int shoulder=limb==PLAYER_LIMB_LEFT_SHOULDER||limb==PLAYER_LIMB_RIGHT_SHOULDER;
#else
    int left=limb==PLAYER_LIMB_L_SHOULDER||limb==PLAYER_LIMB_L_FOREARM;
    int right=limb==PLAYER_LIMB_R_SHOULDER||limb==PLAYER_LIMB_R_FOREARM;
    int shoulder=limb==PLAYER_LIMB_L_SHOULDER||limb==PLAYER_LIMB_R_SHOULDER;
#endif
    if(!(left||right))return; /* Do not rotate wrist/hand joints. */
    LuminaryActions* a=&sLuminary.actions;
    f32 weight=0.0f, extended=0.0f, gather=0.0f;
    switch(a->phase) {
        case LUMINARY_ACTIVATE: weight=Math_SinS((s16)(a->ticks*0x8000/LUMINARY_ACTIVATE_TICKS)); gather=1; break;
        case LUMINARY_GATHER: weight=LuminarySmooth(a->ticks/(f32)LUMINARY_GATHER_TICKS); gather=1; break;
        case LUMINARY_CONDENSE: weight=1;gather=1-LuminarySmooth((a->ticks-LUMINARY_GATHER_TICKS)/(f32)LUMINARY_CONDENSE_TICKS); break;
        case LUMINARY_CHARGED: weight=1; break;
        case LUMINARY_DISCHARGE: weight=1; extended=LuminarySmooth(a->ticks/4.0f); break;
        case LUMINARY_RECOVER: if(sLuminary.anchorRecover&&!right)return;weight=1-LuminarySmooth(a->ticks/(f32)LUMINARY_RECOVERY_TICKS);extended=1;break;
        case LUMINARY_AIM: if(!right)return;weight=LuminarySmooth((a->ticks+1)/5.0f);extended=1;break;
        case LUMINARY_FLIGHT: if(!right)return;weight=1;extended=1;break;
    }
    /* Raise open arms together, then extend toward the ray. Anchor raises only
     * the aiming arm. Separate native shoulder/forearm offsets preserve wrists. */
    rot->z+=(s16)((left?1:-1)*weight*(shoulder ? 0x0A00+0x0800*extended+0x0300*gather :
                                                            0x1300-0x0C00*extended-0x0200*gather));
    if(shoulder)rot->x+=(s16)(weight*(0x0600+0x0700*extended));
}

/* Original small gold geometry; opaque player material is scoped elsewhere.
 * Render matrices translate local vertex coordinates to avoid world-s16 wrapping. */
static const u8 sLuminaryDrawKeys[32]={0};
static Vtx* LuminaryAllocVtx(GraphicsContext* gfxCtx,int count) {
#ifdef HYDRO_HOST_MM
    return GRAPH_ALLOC(gfxCtx,count*sizeof(Vtx));
#else
    return Graph_Alloc(gfxCtx,count*sizeof(Vtx));
#endif
}
static int LuminaryMatrix(PlayState* play,Gfx** dl) {
    MtxF mf;
    Matrix_Get(&mf);
    Mtx* mtx=SkinMatrix_MtxFToNewMtx(play->state.gfxCtx,&mf);
    if(!mtx)return 0;
    gSPMatrix((*dl)++,mtx,G_MTX_LOAD|G_MTX_MODELVIEW|G_MTX_PUSH);
    return 1;
}
static void LuminaryDiamond(PlayState* play,Gfx** dl,Vec3f pos,f32 size,s16 phase,int key,u8 opacity) {
    if(size<0.1f||!opacity)return;
    Vtx* v=LuminaryAllocVtx(play->state.gfxCtx,6);
    if(!v)return;
    v[0]=(Vtx)VTX(0,12,0,0,0,255,250,219,opacity);
    v[1]=(Vtx)VTX(0,-12,0,0,0,255,240,172,opacity);
    v[2]=(Vtx)VTX(7,0,0,0,0,255,184,53,opacity);
    v[3]=(Vtx)VTX(0,0,7,0,0,255,236,138,opacity);
    v[4]=(Vtx)VTX(-7,0,0,0,0,255,210,99,opacity);
    v[5]=(Vtx)VTX(0,0,-7,0,0,255,248,191,opacity);
    FrameInterpolation_RecordOpenChild(&sLuminaryDrawKeys[key],0);
    Matrix_Translate(pos.x,pos.y,pos.z,MTXMODE_NEW);
#ifdef HYDRO_HOST_MM
    Matrix_RotateYS(phase,MTXMODE_APPLY);
#else
    Matrix_RotateY(phase*(M_PI/0x8000),MTXMODE_APPLY);
#endif
    Matrix_Scale(size,size,size,MTXMODE_APPLY);
    if(LuminaryMatrix(play,dl)){
        gSPVertex((*dl)++,(uintptr_t)v,6,0);
        for(int i=2;i<6;++i){
            int n=i==5?2:i+1;
            gSP2Triangles((*dl)++,0,i,n,0,1,n,i,0);
        }
        gSPPopMatrix((*dl)++,G_MTX_MODELVIEW);
    }
    FrameInterpolation_RecordCloseChild();
}
static void LuminaryRing(PlayState* play,Gfx** dl,Vec3f pos,f32 radius,int valid,int key,u8 alpha) {
    FrameInterpolation_RecordOpenChild(&sLuminaryDrawKeys[key],0);
    Matrix_Translate(pos.x,pos.y+2.0f,pos.z,MTXMODE_NEW);
    if(LuminaryMatrix(play,dl)){
        for(int part=0;part<2;++part){
            Vtx* v=LuminaryAllocVtx(play->state.gfxCtx,18);
            if(!v)break;
            for(int i=0;i<=8;++i){
                s16 a=(s16)((part*8+i)*0x1000);
                f32 c=Math_CosS(a),s=Math_SinS(a);
                v[2*i]=(Vtx)VTX((s16)(s*(radius-1)),0,(s16)(c*(radius-1)),0,0,
                                255,valid?244:58,valid?175:26,alpha);
                v[2*i+1]=(Vtx)VTX((s16)(s*(radius+1.8f)),0,(s16)(c*(radius+1.8f)),0,0,
                                  255,valid?170:45,valid?38:18,alpha/2);
            }
            gSPVertex((*dl)++,(uintptr_t)v,18,0);
            for(int i=0;i<16;i+=2)gSP2Triangles((*dl)++,i,i+1,i+2,0,i+1,i+3,i+2,0);
        }
        if(!valid){
            Vtx* v=LuminaryAllocVtx(play->state.gfxCtx,8);
            if(v){
                const int x=10,w=2;
                v[0]=(Vtx)VTX(-x,0,-x+w,0,0,255,40,20,alpha);
                v[1]=(Vtx)VTX(-x+w,0,-x,0,0,255,40,20,alpha);
                v[2]=(Vtx)VTX(x,0,x-w,0,0,255,40,20,alpha);
                v[3]=(Vtx)VTX(x-w,0,x,0,0,255,40,20,alpha);
                v[4]=(Vtx)VTX(-x,0,x-w,0,0,255,40,20,alpha);
                v[5]=(Vtx)VTX(-x+w,0,x,0,0,255,40,20,alpha);
                v[6]=(Vtx)VTX(x,0,-x+w,0,0,255,40,20,alpha);
                v[7]=(Vtx)VTX(x-w,0,-x,0,0,255,40,20,alpha);
                gSPVertex((*dl)++,(uintptr_t)v,8,0);
                gSP2Triangles((*dl)++,0,1,2,0,0,2,3,0);
                gSP2Triangles((*dl)++,4,5,6,0,4,6,7,0);
            }
        }
        gSPPopMatrix((*dl)++,G_MTX_MODELVIEW);
    }
    FrameInterpolation_RecordCloseChild();
}
static void LuminaryRay(PlayState* play,Gfx** dl,Vec3f origin,Vec3f end,f32 width,u8 alpha,int key) {
    Vec3f d=LuminaryDelta(end,origin);
    if(LuminaryLength(d)<1.0f)return;
    Vec3f side=LuminaryNormalize((Vec3f){d.z,0,-d.x},(Vec3f){1,0,0});
    Vec3f up=LuminaryNormalize((Vec3f){side.y*d.z-side.z*d.y,side.z*d.x-side.x*d.z,side.x*d.y-side.y*d.x},(Vec3f){0,1,0});
    FrameInterpolation_RecordOpenChild(&sLuminaryDrawKeys[key],0);
    Matrix_Translate(origin.x,origin.y,origin.z,MTXMODE_NEW);
    if(LuminaryMatrix(play,dl)){
        Vtx* v=LuminaryAllocVtx(play->state.gfxCtx,12);
        if(v){
            for(int j=0;j<2;++j){
                Vec3f b=j?up:side;
                for(int i=0;i<3;++i){
                    Vec3f local=LuminaryAdd((Vec3f){0,0,0},b,width*(i-1));
                    u8 a=i==1?alpha:0;
                    v[j*6+i]=(Vtx)VTX((s16)local.x,(s16)local.y,(s16)local.z,0,0,255,245,187,a);
                    local=LuminaryAdd(local,d,1);
                    v[j*6+i+3]=(Vtx)VTX((s16)local.x,(s16)local.y,(s16)local.z,0,0,255,221,100,a);
                }
            }
            gSPVertex((*dl)++,(uintptr_t)v,12,0);
            for(int j=0;j<2;++j)for(int i=0;i<2;++i){
                int a=j*6+i;
                gSP2Triangles((*dl)++,a,a+1,a+4,0,a,a+4,a+3,0);
            }
        }
        gSPPopMatrix((*dl)++,G_MTX_MODELVIEW);
    }
    FrameInterpolation_RecordCloseChild();
}
static Vec3f LuminaryHandCenter(PlayState* play,Player* p,int localBody) {
    Vec3f pos;
    Vec3f dir=LuminaryLanceAim(play,p,&pos);
    f32 h=Player_GetHeight(p);
    if(sLuminary.firstPerson){
        Camera* cam=Play_GetCamera(play,CAM_ID_MAIN);
        pos=LuminaryAdd(cam->eye,dir,27.0f);
        pos.y-=8.0f;
        return pos;
    }
    if(localBody){
#ifdef HYDRO_HOST_MM
        Vec3f l=p->bodyPartsPos[PLAYER_BODYPART_LEFT_HAND],r=p->bodyPartsPos[PLAYER_BODYPART_RIGHT_HAND];
#else
        Vec3f l=p->bodyPartsPos[PLAYER_BODYPART_L_HAND],r=p->bodyPartsPos[PLAYER_BODYPART_R_HAND];
#endif
        if(LuminaryLength(LuminaryDelta(l,p->actor.world.pos))<h*1.5f&&
           LuminaryLength(LuminaryDelta(r,p->actor.world.pos))<h*1.5f){
            pos=(Vec3f){(l.x+r.x)*0.5f,(l.y+r.y)*0.5f,(l.z+r.z)*0.5f};
            return LuminaryAdd(pos,dir,3.0f);
        }
    }
    return LuminaryAdd(pos,dir,h*0.4f);
}
static void LuminaryDraw(PlayState* play,Player* p,int localBody) {
    if(!LuminaryActive(p)||p!=GET_PLAYER(play)||p->actor.scale.y<=0.0f)return;
    LuminaryActions* a=&sLuminary.actions;
    if(a->phase==LUMINARY_IDLE&&!sLuminary.arrival)return;
    GraphicsContext* gfxCtx=play->state.gfxCtx;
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
    s16 phase=(s16)(play->gameplayFrames*0x700);
    f32 h=Player_GetHeight(p);
    if(a->phase==LUMINARY_ACTIVATE&&localBody){
        f32 progress=a->ticks/(f32)LUMINARY_ACTIVATE_TICKS;
        f32 envelope=Math_SinS((s16)(progress*0x8000));
        for(int i=0;i<8;++i){
            Vec3f pos=p->actor.world.pos;
            s16 spin=phase+i*0x2000;
            f32 r=h*(0.55f-progress*0.28f);
            pos.x+=Math_SinS(spin)*r;
            pos.z+=Math_CosS(spin)*r;
            pos.y+=h*(0.15f+0.7f*progress+i*0.035f);
            LuminaryDiamond(play,&POLY_XLU_DISP,pos,0.27f*envelope,spin,i,(u8)(220*envelope));
        }
    }
    if(LuminaryActions_IsCharging(a)&&(localBody||sLuminary.firstPerson)){
        Vec3f center=LuminaryHandCenter(play,p,localBody);
        f32 gather=LuminarySmooth(a->ticks/(f32)LUMINARY_GATHER_TICKS);
        f32 condense=LuminarySmooth((a->ticks-LUMINARY_GATHER_TICKS)/(f32)LUMINARY_CONDENSE_TICKS);
        f32 energy=0.45f*gather+0.55f*condense;
        LuminaryDiamond(play,&POLY_XLU_DISP,center,0.19f+0.41f*energy,phase,8,(u8)(240*energy));
        for(int i=0;i<6;++i){
            Vec3f pos=center;
            s16 orbit=phase+i*0x2AAA;
            f32 radius=h*(0.32f-0.18f*condense);
            pos.x+=radius*Math_SinS(orbit);pos.y+=radius*Math_CosS(orbit);
            pos.z+=Math_SinS(orbit+i*0x2000)*radius*0.35f;
            LuminaryDiamond(play,&POLY_XLU_DISP,pos,0.11f+energy*0.08f,orbit,i+9,(u8)(170*energy));
        }
    }
    if(a->phase==LUMINARY_DISCHARGE){
        f32 fade=1.0f-a->ticks/(f32)LUMINARY_DISCHARGE_TICKS;
        Vec3f beamOrigin=sLuminary.beamOrigin;
        if(localBody||sLuminary.firstPerson) {
            Vec3f hand=LuminaryHandCenter(play,p,localBody);
            /* Do not draw from a hand/camera that has drifted away from the actual shot. */
            if(LuminaryLength(LuminaryDelta(hand,beamOrigin))<h*0.8f&&
               LuminaryLineClear(play,hand,sLuminary.beamEnd))beamOrigin=hand;
        }
        LuminaryRay(play,&POLY_XLU_DISP,beamOrigin,sLuminary.beamEnd,3.0f+fade*3.0f,(u8)(140+fade*115),15);
        LuminaryDiamond(play,&POLY_XLU_DISP,beamOrigin,0.45f*fade,phase,16,220);
    }
    if(a->phase==LUMINARY_AIM){
        LuminaryRing(play,&POLY_XLU_DISP,sLuminary.marker,h*0.32f,sLuminary.valid,17,210);
        if(sLuminary.valid) {
            Vec3f pos=sLuminary.target;pos.y+=h*0.65f;
            LuminaryDiamond(play,&POLY_XLU_DISP,pos,0.33f,phase,18,155);
        }
    }
    if(a->phase==LUMINARY_FLIGHT&&sLuminary.dartTicks){
        LuminaryDiamond(play,&POLY_XLU_DISP,sLuminary.dart,0.5f,phase,19,255);
        Vec3f source=sLuminary.launchPos;source.y+=h*0.67f;
        Vec3f tail=LuminaryAdd(sLuminary.dart,LuminaryNormalize(LuminaryDelta(source,sLuminary.dart),(Vec3f){0,0,0}),20.0f);
        LuminaryRay(play,&POLY_XLU_DISP,tail,sLuminary.dart,4.0f,190,20);
        LuminaryRing(play,&POLY_XLU_DISP,sLuminary.target,h*0.32f,1,21,135);
    }
    if(sLuminary.arrival){
        f32 fade=sLuminary.arrival/10.0f;
        LuminaryRing(play,&POLY_XLU_DISP,p->actor.world.pos,h*(0.7f-fade*0.45f),1,22,(u8)(230*fade));
    }
    if(a->phase==LUMINARY_RECOVER&&localBody){
        f32 fade=1.0f-a->ticks/(f32)LUMINARY_RECOVERY_TICKS;
        Vec3f center=LuminaryHandCenter(play,p,1);
        for(int i=0;i<3;++i){
            Vec3f pos=center;
            pos.x+=Math_SinS(phase+i*0x5555)*h*(0.32f+0.1f*(1-fade));
            pos.y+=h*0.1f*fade;
            pos.z+=Math_CosS(phase+i*0x5555)*h*0.20f;
            LuminaryDiamond(play,&POLY_XLU_DISP,pos,0.13f*fade,phase,i+23,(u8)(170*fade));
        }
    }
    Matrix_Pop();
#ifdef HYDRO_HOST_MM
    Gfx_SetupDL25_Xlu(gfxCtx);
#else
    Gfx_SetupDL_25Xlu(gfxCtx);
#endif
    CLOSE_DISPS(gfxCtx);
}
#undef LUMINARY_REACH
#undef LUMINARY_DART_SPEED
#undef LUMINARY_LANCE_SPEED
#undef LUMINARY_LANCE_RADIUS
