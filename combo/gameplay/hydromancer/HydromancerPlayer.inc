/* Included once in each native player TU. Private to that game's live player. */
#include "combo/gameplay/hydromancer/HydromancerActions.h"
#define HYDRO_POOL 8
typedef struct HydroShot {
    ColliderCylinder hit;
    Vec3f pos, direction;
    u8 life, kind, registered;
    u32 generation;
} HydroShot;
static struct {
    PlayState* play;
    Player* owner;
    HydroActions actions;
    HydroShot shots[HYDRO_POOL];
    ColliderCylinder guard;
    MedallionLoop torrentLoop, barrierLoop;
    u8 impactCooldown;
    u32 savedCur, savedPress, savedRel, filteredMask, lastFrame;
    s32 health;
    u8 filtered, active, rippleClock, visualBarrier, waveVisual, firstPerson;
    s8 room;
} sHydro;

static int HydroEnabled(void) {
    return CVarGetInteger("gEnhancements.SkijerNEI.SW97Medallions", 0) &&
           CVarGetInteger(HYDROMANCER_ALTERNATIVE_CVAR, 0);
}
static int HydroOwned(void) {
#ifdef HYDRO_HOST_MM
    return (Nei_Save()->ootQuestItems & (1u << OOT_QUEST_MEDALLION_WATER)) != 0;
#else
    return CHECK_QUEST_ITEM(QUEST_MEDALLION_WATER) != 0;
#endif
}
static int HydroHuman(Player* p) {
#ifdef HYDRO_HOST_MM
    if (p->transformation != PLAYER_FORM_HUMAN) return 0;
#endif
    return !TransformMasks_IsTransformedAny() && !Sm64Mario_IsReady();
}
static void HydroReset(Player* p) {
    if (sHydro.owner == p) {
        MedallionLoop_Stop(&sHydro.torrentLoop);
        MedallionLoop_Stop(&sHydro.barrierLoop);
        sHydro.impactCooldown = 0;
        sHydro.active = 0;
        sHydro.owner = NULL;
        sHydro.play = NULL;
        /* A collider may already be registered in this update: keep its storage
         * intact until the collision context has moved on. */
        for (int i = 0; i < HYDRO_POOL; ++i) {
            sHydro.shots[i].life = 0;
            sHydro.shots[i].hit.base.atFlags &= ~AT_ON;
        }
        sHydro.guard.base.acFlags &= ~AC_ON;
        sHydro.visualBarrier = sHydro.waveVisual = 0;
        HydroActions_CancelInput(&sHydro.actions);
    }
}
u8 Hydromancer_IsActive(Player* p) {
    return sHydro.active && sHydro.owner == p && HydroEnabled() && HydroOwned() && HydroHuman(p);
}
static int HydroBodyReady(Player* p) {
    return Hydromancer_IsActive(p) && sHydro.actions.gathering <= HYDRO_GATHER_TICKS / 2;
}
u8 Hydromancer_WalksOnWater(Player* p) {
    return Hydromancer_IsActive(p) ||
           (p && !(p->stateFlags1 & PLAYER_STATE1_DEAD) &&
            MedallionAppearance_UsesWaterWalking(MedallionCosmeticAppearance(gPlayState, p)));
}
/* These input owners take priority over medallion forms, just as they do
 * for Banjo. Unlike Banjo, water and light intentionally allow the pure
 * first-person look camera; aiming a native item or a modal box is not that
 * camera context. All the early forms share this predicate. */
static int HydroFirstPerson(PlayState* play) {
#ifdef HYDRO_HOST_MM
    return Play_GetCamera(play, CAM_ID_MAIN)->mode == CAM_MODE_FIRSTPERSON;
#else
    return Play_GetCamera(play, CAM_ID_MAIN)->mode == CAM_MODE_FIRST_PERSON;
#endif
}
static int HydroControls(PlayState* play, Player* p) {
    if (p != GET_PLAYER(play) || !HydroHuman(p) || play->pauseCtx.state != 0 ||
        play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF ||
        play->msgCtx.msgMode != MSGMODE_NONE || Play_InCsMode(play) ||
        (p->stateFlags3 & PLAYER_STATE3_PAUSE_ACTION_FUNC)) return 0;
#ifdef COMBO_BUILD
    if (MagicMirror_PromptOwnsPlayer(play, p)) return 0;
#endif
#ifdef HYDRO_HOST_MM
    const int lookCamera = p->unk_AA5 == PLAYER_UNKAA5_1 && HydroFirstPerson(play);
    if ((gSaveContext.minigameStatus != MINIGAME_STATUS_END &&
         gSaveContext.minigameStatus != MINIGAME_STATUS_INACTIVE) ||
        play->actorCtx.isOverrideInputOn || play->bButtonAmmoPlusOne != 0 ||
        p->heldItemAction == PLAYER_IA_FISHING_ROD || CustomItems_BlocksMovement(p) ||
        (play->actorCtx.flags & ACTORCTX_FLAG_PICTO_BOX_ON) ||
        (p->actor.flags & ACTOR_FLAG_OCARINA_INTERACTION) ||
        ((p->unk_AA5 != PLAYER_UNKAA5_0 || (p->stateFlags1 & PLAYER_STATE1_100000)) && !lookCamera)) return 0;
    return !(p->stateFlags1 & (PLAYER_STATE1_1 | PLAYER_STATE1_4 | PLAYER_STATE1_20 |
               PLAYER_STATE1_TALKING | PLAYER_STATE1_DEAD | PLAYER_STATE1_400 |
               PLAYER_STATE1_CARRYING_ACTOR | PLAYER_STATE1_2000 | PLAYER_STATE1_4000 |
               PLAYER_STATE1_800000 | PLAYER_STATE1_4000000 | PLAYER_STATE1_8000000 |
               PLAYER_STATE1_10000000 | PLAYER_STATE1_20000000));
#else
    if (play->shootingGalleryStatus != 0 || play->bombchuBowlingStatus != 0 ||
        p->heldItemAction == PLAYER_IA_FISHING_POLE || Beetle_HasFlightCamera(play)) return 0;
    return !(p->stateFlags1 & (PLAYER_STATE1_LOADING | PLAYER_STATE1_INPUT_DISABLED |
               PLAYER_STATE1_TALKING | PLAYER_STATE1_DEAD | PLAYER_STATE1_GETTING_ITEM |
               PLAYER_STATE1_CARRYING_ACTOR | PLAYER_STATE1_HANGING_OFF_LEDGE | PLAYER_STATE1_CLIMBING_LEDGE |
               PLAYER_STATE1_CLIMBING_LADDER | PLAYER_STATE1_ON_HORSE | PLAYER_STATE1_DAMAGED |
               PLAYER_STATE1_IN_WATER | PLAYER_STATE1_IN_ITEM_CS));
#endif
}
static int HydroHealth(void) {
#ifdef HYDRO_HOST_MM
    return gSaveContext.save.saveInfo.playerData.health;
#else
    return gSaveContext.health;
#endif
}
static void HydroSplash(PlayState* play, Vec3f pos, s16 scale) {
    Color_RGBA8 prim = { 205, 252, 255, 155 };
    Color_RGBA8 env = { 38, 126, 182, 90 };
    EffectSsGSplash_Spawn(play, &pos, &prim, &env, 0, scale);
}
static void HydroFootstep(Player* p, int heavy) {
    if (!Hydromancer_IsActive(p) || !sHydro.play) return;
    Vec3f pos = p->actor.world.pos;
    pos.y += 1.0f;
    EffectSsGRipple_Spawn(sHydro.play, &pos, heavy ? 120 : 65, heavy ? 360 : 180, 0);
    if (heavy) HydroSplash(sHydro.play, pos, 120);
}
static int HydroUseItem(PlayState* play, Player* p, s32 item) {
    if (p != GET_PLAYER(play) || !HydroEnabled() ||
        (play->state.input[0].cur.button & BTN_L)) return 0;
    if (item != ITEM_MEDALLION_WATER) {
        if (sMedallionExplicitItemUse && item != ITEM_NONE && Hydromancer_IsActive(p))
            HydroReset(p);
        return 0;
    }
    /* Never fall through to the old water spell with the alternative selected. */
    if (Hydromancer_IsActive(p)) {
        Player_PlaySfx(p, NA_SE_EV_OUT_OF_WATER);
        HydroReset(p);
        return 1;
    }
    if (!HydroOwned() || !HydroControls(play, p) || !ItemMagic_HasEnough(play, HYDRO_ENTRY_COST)) {
        #ifdef HYDRO_HOST_MM
        Audio_PlaySfx(NA_SE_SY_ERROR);
#else
        Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
#endif
        return 1;
    }
    PyrebornReset(p);
    ItemMagic_Consume(play, HYDRO_ENTRY_COST);
    sHydro.play = play;
    sHydro.owner = p;
    sHydro.room = play->roomCtx.curRoom.num;
    sHydro.lastFrame = play->state.frames;
    sHydro.health = HydroHealth();
    sHydro.active = 1;
    sHydro.rippleClock = sHydro.firstPerson = sHydro.waveVisual = sHydro.visualBarrier = 0;
    HydroActions_Enter(&sHydro.actions);
    Player_PlaySfx(p, NA_SE_EV_JUMP_OUT_WATER);
    HydroFootstep(p, 1);
    Player_UseItem(play, p, ITEM_NONE);
    return 1;
}
static Vec3f HydroAim(PlayState* play, Player* p, Vec3f* origin) {
    Vec3f dir = { Math_SinS(p->actor.shape.rot.y), 0.0f, Math_CosS(p->actor.shape.rot.y) };
    *origin = p->actor.world.pos;
    origin->y += Player_GetHeight(p) * 0.67f;
    if (sHydro.firstPerson) {
        Camera* cam = Play_GetCamera(play, CAM_ID_MAIN);
        dir = (Vec3f){ cam->at.x - cam->eye.x, cam->at.y - cam->eye.y, cam->at.z - cam->eye.z };
        *origin = cam->eye;
    } else if (p->focusActor && (p->focusActor->category == ACTORCAT_ENEMY ||
                                 p->focusActor->category == ACTORCAT_BOSS)) {
        Vec3f target = p->focusActor->focus.pos;
        dir = (Vec3f){ target.x - origin->x, target.y - origin->y, target.z - origin->z };
    }
    f32 length = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (length < 0.01f) return (Vec3f){ Math_SinS(p->actor.shape.rot.y), 0, Math_CosS(p->actor.shape.rot.y) };
    dir.x /= length; dir.y /= length; dir.z /= length;
    return dir;
}
static void HydroSpawn(PlayState* play, Player* p, u8 kind) {
    HydroShot* shot = NULL;
    for (int i = 0; i < HYDRO_POOL; ++i) {
        if (!sHydro.shots[i].life && !sHydro.shots[i].registered) { shot = &sHydro.shots[i]; break; }
    }
    if (!shot) return;
    const int radial = kind == HYDRO_BARRIER || kind == HYDRO_WAVE;
    const int radius = kind == HYDRO_WAVE ? 74 : kind == HYDRO_BARRIER ? 43 : kind == HYDRO_TORRENT ? 20 : 12;
    const int height = radial ? (int)Player_GetHeight(p) : radius * 2;
#ifdef HYDRO_HOST_MM
    ColliderCylinderInit init = {
        { COL_MATERIAL_NONE, AT_ON | AT_TYPE_PLAYER, AC_NONE, OC1_NONE, OC2_NONE, COLSHAPE_CYLINDER },
        { ELEM_MATERIAL_UNK2, { DMG_ICE_ARROW, 0, kind == HYDRO_TORRENT ? 1 : 2 },
          { 0, 0, 0 }, ATELEM_ON | ATELEM_SFX_NORMAL, ACELEM_NONE, OCELEM_NONE },
        { radius, height, 0, { 0, 0, 0 } }
    };
    Collider_InitAndSetCylinder(play, &shot->hit, &p->actor, &init);
#else
    ColliderCylinderInit init = {
        { COLTYPE_NONE, AT_ON | AT_TYPE_PLAYER, AC_NONE, OC1_NONE, OC2_NONE, COLSHAPE_CYLINDER },
        { ELEMTYPE_UNK1, { DMG_MAGIC_ICE, 0, kind == HYDRO_TORRENT ? 1 : 2 },
          { 0, 0, 0 }, TOUCH_ON, BUMP_NONE, OCELEM_NONE },
        { radius, height, 0, { 0, 0, 0 } }
    };
    Collider_InitCylinder(play, &shot->hit);
    Collider_SetCylinder(play, &shot->hit, &p->actor, &init);
#endif
    ++shot->generation;
    shot->kind = kind;
    shot->life = radial ? 1 : kind == HYDRO_TORRENT ? 9 : 20;
    shot->registered = 0;
    shot->direction = HydroAim(play, p, &shot->pos);
    if (radial) {
        shot->pos = p->actor.world.pos;
        MagicIce_MeltIceShelters(play, &shot->pos, radius);
        if (kind == HYDRO_WAVE) Player_PlaySfx(p, NA_SE_EV_DIVE_INTO_WATER_L);
    }
    else {
        /* Aim from inside the player/camera; don't teleport a projectile beyond thin walls. */
        shot->pos.y -= radius * 0.35f;
        /* Torrent is one refreshed stream, not a swim cue per pellet. */
        if (kind == HYDRO_BOLT) Player_PlaySfx(p, NA_SE_EV_DIVE_INTO_WATER);
    }
}
/* World impact audio is bounded across the whole projectile pool so that a
 * sustained torrent against a nearby wall cannot consume the SFX channels. */
static void HydroImpactAudio(PlayState* play, Vec3f pos, u16 sfxId) {
    if (sHydro.impactCooldown) return;
    SoundSource_PlaySfxAtFixedWorldPos(play, &pos, 20, sfxId);
    sHydro.impactCooldown = 5;
}
static void HydroSustainAudio(PlayState* play, Player* p, int castAllowed, int b, int previousBarrier) {
    Vec3f pos = p->actor.world.pos;
    pos.y += Player_GetHeight(p) * 0.55f;
    if (sHydro.visualBarrier) {
        if (!previousBarrier) Player_PlaySfx(p, NA_SE_EV_OUT_OF_WATER_L);
        else if (sHydro.guard.base.acFlags & AC_HIT)
            HydroImpactAudio(play, pos, NA_SE_EV_DIVE_INTO_WATER);
        MedallionLoop_Update(play, &sHydro.barrierLoop, &pos, NA_SE_EV_WATER_CONVECTION, 0.40f);
    } else {
        MedallionLoop_Stop(&sHydro.barrierLoop);
        if (previousBarrier && castAllowed) Player_PlaySfx(p, NA_SE_EV_OUT_OF_WATER);
    }
    if (castAllowed && b && !sHydro.visualBarrier && sHydro.actions.pose == HYDRO_TORRENT) {
        MedallionLoop_Update(play, &sHydro.torrentLoop, &pos, NA_SE_EV_WATER_WALL, 0.55f);
    } else {
        MedallionLoop_Stop(&sHydro.torrentLoop);
    }
}
static void HydroTickShots(PlayState* play, Player* p, int allowed) {
    for (int i = 0; i < HYDRO_POOL; ++i) {
        HydroShot* s = &sHydro.shots[i];
        const int radial = s->kind == HYDRO_WAVE || s->kind == HYDRO_BARRIER;
        if (s->registered) {
            if ((s->hit.base.atFlags & AT_HIT) && s->hit.base.at && allowed) {
                Actor* target = s->hit.base.at;
                #ifdef HYDRO_HOST_MM
                Actor* live = play->actorCtx.actorLists[ACTORCAT_ENEMY].first;
#else
                Actor* live = play->actorCtx.actorLists[ACTORCAT_ENEMY].head;
#endif
                while (live && live != target) live = live->next;
                if ((s->kind == HYDRO_TORRENT || radial) && live && live->update) {
                    Vec3f dir = s->direction;
                    if (radial) {
                        dir.x = target->world.pos.x - p->actor.world.pos.x;
                        dir.z = target->world.pos.z - p->actor.world.pos.z;
                        f32 d = sqrtf(dir.x * dir.x + dir.z * dir.z);
                        if (d > 0.1f) { dir.x /= d; dir.z /= d; }
                        else { dir.x = dir.z = 0; }
                    }
                    target->colChkInfo.displacement.x += dir.x * 7.0f;
                    target->colChkInfo.displacement.z += dir.z * 7.0f;
                }
                if (!radial) {
                    HydroSplash(play, s->pos, 105);
                    HydroImpactAudio(play, s->pos, NA_SE_EV_WATERDROP);
                }
                s->life = 0;
            }
            if (s->hit.base.atFlags & AT_BOUNCED) {
                if (allowed && !radial) HydroImpactAudio(play, s->pos, NA_SE_EV_WATERDROP);
                s->life = 0;
            }
            s->registered = 0;
        }
        if (!allowed) s->life = 0;
        if (!s->life) continue;
        if (!radial) {
            f32 speed = s->kind == HYDRO_TORRENT ? 15.0f : 17.0f;
            Vec3f next = { s->pos.x + s->direction.x * speed, s->pos.y + s->direction.y * speed,
                           s->pos.z + s->direction.z * speed };
            Vec3f impact;
            CollisionPoly* poly;
            s32 bgId;
            if (BgCheck_EntityLineTest1(&play->colCtx, &s->pos, &next, &impact, &poly, 1, 1, 1, 1, &bgId)) {
                MagicIce_MeltIceShelters(play, &impact, 30.0f);
                HydroSplash(play, impact, 115);
                HydroImpactAudio(play, impact, NA_SE_EV_WATERDROP);
                s->life = 0;
                continue;
            }
            s->pos = next;
        }
        s->hit.dim.pos.x = (s16)s->pos.x;
        s->hit.dim.pos.y = (s16)(s->pos.y - (radial ? 0 : s->hit.dim.height / 2));
        s->hit.dim.pos.z = (s16)s->pos.z;
        CollisionCheck_SetAT(play, &play->colChkCtx, &s->hit.base);
        s->registered = 1;
        --s->life;
    }
}
/* Guard native incoming hit volumes without touching the health or invulnerability timers.
 * The ordinary player hitbox remains registered (large/unblockable attacks can still hit). */
static void HydroRegisterGuard(PlayState* play, Player* p) {
    const int height = (int)Player_GetHeight(p);
#ifdef HYDRO_HOST_MM
    ColliderCylinderInit init = {
        { COL_MATERIAL_NONE, AT_NONE, AC_ON | AC_HARD | AC_TYPE_ENEMY, OC1_NONE, OC2_NONE, COLSHAPE_CYLINDER },
        { ELEM_MATERIAL_UNK2, { 0, 0, 0 }, { 0xFFFFFFFF, 0, 0 }, ATELEM_NONE, ACELEM_ON, OCELEM_NONE },
        { 38, height, 0, { 0, 0, 0 } }
    };
    Collider_InitAndSetCylinder(play, &sHydro.guard, &p->actor, &init);
#else
    ColliderCylinderInit init = {
        { COLTYPE_NONE, AT_NONE, AC_ON | AC_HARD | AC_TYPE_ENEMY, OC1_NONE, OC2_NONE, COLSHAPE_CYLINDER },
        { ELEMTYPE_UNK1, { 0, 0, 0 }, { 0xFFFFFFFF, 0, 0 }, TOUCH_NONE, BUMP_ON, OCELEM_NONE },
        { 38, height, 0, { 0, 0, 0 } }
    };
    Collider_InitCylinder(play, &sHydro.guard);
    Collider_SetCylinder(play, &sHydro.guard, &p->actor, &init);
#endif
    Collider_UpdateCylinder(&p->actor, &sHydro.guard);
    CollisionCheck_SetAC(play, &play->colChkCtx, &sHydro.guard.base);
}
static void HydroBeginInput(PlayState* play, Player* p) {
    if (p != GET_PLAYER(play) || sHydro.owner != p) return;
    if (sHydro.play != play || !Hydromancer_IsActive(p) || (p->stateFlags1 & PLAYER_STATE1_DEAD) ||
        play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF) {
        HydroReset(p);
        return;
    }
    int previousBarrier = sHydro.visualBarrier;
    const int roomChanged = sHydro.room != play->roomCtx.curRoom.num;
    if (roomChanged) {
        MedallionLoop_Stop(&sHydro.torrentLoop);
        MedallionLoop_Stop(&sHydro.barrierLoop);
        previousBarrier = sHydro.impactCooldown = 0;
        memset(sHydro.shots, 0, sizeof(sHydro.shots));
        sHydro.room = play->roomCtx.curRoom.num;
    }
    int allowed = HydroControls(play, p);
    Input* pad = &play->state.input[0];
    sHydro.firstPerson = HydroFirstPerson(play);
    u32 exitButton = 0;
    if (allowed && !(pad->cur.button & BTN_L)) {
#ifdef HYDRO_HOST_MM
        for (int i = 1; i < 4; ++i)
            if ((pad->press.button & sPlayerItemButtons[i]) &&
                Player_GetItemOnButton(play, p, (EquipSlot)i) == ITEM_MEDALLION_WATER)
                exitButton |= sPlayerItemButtons[i];
        if (CVarGetInteger("gEnhancements.Dpad.DpadEquips", 0))
            for (int i = 0; i < 4; ++i)
                if ((pad->press.button & sDpadItemButtons[i]) &&
                    Player_Dpad_GetItemOnButton(play, p, (DpadEquipSlot)i) == ITEM_MEDALLION_WATER)
                    exitButton |= sDpadItemButtons[i];
#else
        const u16 buttons[] = { BTN_B, BTN_CLEFT, BTN_CDOWN, BTN_CRIGHT, BTN_DUP, BTN_DDOWN, BTN_DLEFT, BTN_DRIGHT };
        for (int i = 1; i < 8; ++i)
            if ((pad->press.button & buttons[i]) && Player_GetItemOnButton(play, i) == ITEM_MEDALLION_WATER)
                exitButton |= buttons[i];
#endif
    }
    if (exitButton) {
        Player_PlaySfx(p, NA_SE_EV_OUT_OF_WATER);
        HydroReset(p);
        sHydro.filtered = 1;
        sHydro.filteredMask = exitButton | BTN_B | BTN_R;
        sHydro.savedCur = pad->cur.button;
        sHydro.savedPress = pad->press.button;
        sHydro.savedRel = pad->rel.button;
        pad->cur.button &= ~sHydro.filteredMask;
        pad->press.button &= ~sHydro.filteredMask;
        pad->rel.button &= ~sHydro.filteredMask;
        return;
    }
    int b = (pad->cur.button & BTN_B) != 0;
    int r = (pad->cur.button & BTN_R) != 0;
    /* GameState frames advance through pause/menu even while the player is
     * not updated. Consume no stale release or pending held cast on resume,
     * damage, or room handoff. A real tap must present its release edge. */
    const int health = HydroHealth();
    const int interrupted = roomChanged || (play->state.frames - sHydro.lastFrame > 1) ||
                            health < sHydro.health || (p->cylinder.base.acFlags & AC_HIT) ||
                            (sHydro.actions.armed && !b && !(pad->rel.button & BTN_B));
    sHydro.lastFrame = play->state.frames;
    sHydro.health = health;
    /* L remains reserved for elemental arrow selection, not casting. */
    const int castAllowed = allowed && !interrupted && !(pad->cur.button & BTN_L);
    unsigned events = HydroActions_Tick(&sHydro.actions, castAllowed, sHydro.firstPerson, b,
                                        (pad->press.button & BTN_B) != 0, r);
    sHydro.visualBarrier = castAllowed && !sHydro.firstPerson && r && !sHydro.actions.rBlocked &&
                           !sHydro.actions.gathering;
    if (sHydro.impactCooldown) --sHydro.impactCooldown;
    HydroSustainAudio(play, p, castAllowed, b, previousBarrier);
    if (sHydro.visualBarrier) HydroRegisterGuard(play, p);
    if (sHydro.waveVisual) --sHydro.waveVisual;
    if (events & HYDRO_WAVE) sHydro.waveVisual = 9;
    for (unsigned k = 1; k <= HYDRO_WAVE; k <<= 1) if (events & k) HydroSpawn(play, p, (u8)k);
    HydroTickShots(play, p, allowed && !interrupted);
    if (!allowed || (pad->cur.button & BTN_L)) return;
    sHydro.filtered = 1;
    sHydro.filteredMask = BTN_B | BTN_R;
    sHydro.savedCur = pad->cur.button;
    sHydro.savedPress = pad->press.button;
    sHydro.savedRel = pad->rel.button;
    pad->cur.button &= ~(BTN_B | BTN_R);
    pad->press.button &= ~(BTN_B | BTN_R);
    pad->rel.button &= ~(BTN_B | BTN_R);
}
static void HydroEndInput(PlayState* play, Player* p) {
    if (!sHydro.filtered || p != GET_PLAYER(play)) return;
    Input* pad = &play->state.input[0];
    pad->cur.button = (pad->cur.button & ~sHydro.filteredMask) | (sHydro.savedCur & sHydro.filteredMask);
    pad->press.button = (pad->press.button & ~sHydro.filteredMask) | (sHydro.savedPress & sHydro.filteredMask);
    pad->rel.button = (pad->rel.button & ~sHydro.filteredMask) | (sHydro.savedRel & sHydro.filteredMask);
    sHydro.filtered = 0;
}
/* Pose offsets affect shoulders/forearms only; never flip the fitted wrists. */
void Hydromancer_PoseArm(Player* p, int limb, Vec3s* rot) {
    if (!Hydromancer_IsActive(p)) return;
    const HydroActions* a = &sHydro.actions;
#ifdef HYDRO_HOST_MM
    int left = limb == PLAYER_LIMB_LEFT_SHOULDER || limb == PLAYER_LIMB_LEFT_FOREARM;
    int right = limb == PLAYER_LIMB_RIGHT_SHOULDER || limb == PLAYER_LIMB_RIGHT_FOREARM;
    int shoulder = limb == PLAYER_LIMB_LEFT_SHOULDER || limb == PLAYER_LIMB_RIGHT_SHOULDER;
#else
    int left = limb == PLAYER_LIMB_L_SHOULDER || limb == PLAYER_LIMB_L_FOREARM;
    int right = limb == PLAYER_LIMB_R_SHOULDER || limb == PLAYER_LIMB_R_FOREARM;
    int shoulder = limb == PLAYER_LIMB_L_SHOULDER || limb == PLAYER_LIMB_R_SHOULDER;
#endif
    if (!(left || right) || (!a->pose && !a->gathering)) return;
    if (a->pose == HYDRO_BOLT && ((a->hand && !right) || (!a->hand && !left))) return;
    f32 strength = a->gathering ? Math_SinS((s16)((HYDRO_GATHER_TICKS - a->gathering) * 0x8000 / HYDRO_GATHER_TICKS))
                                : a->pose == HYDRO_BOLT ? a->poseTicks / 5.0f : 1.0f;
    rot->z += (s16)((left ? 1 : -1) * strength * (shoulder ? 0x1200 : 0x900));
    if (shoulder) rot->x += (s16)(strength * (a->pose == HYDRO_BOLT ? 0xD00 : 0x700));
}

#include "HydromancerDraw.h"
#undef HYDRO_POOL
