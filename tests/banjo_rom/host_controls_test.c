#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <libultraship/log/luslog.h>

#include "global.h"
#include "objects/gameplay_keep/gameplay_keep.h"
#include "z_en_bom.h"
#include "combo/gameplay/banjo/BanjoActions.h"
#include "combo/gameplay/banjo/BanjoSfx.h"

#ifdef MM_BUILD_DLL
#include "2s2h/GameInteractor/GameInteractor.h"
#include "overlays/actors/ovl_En_Ishi/z_en_ishi.h"
#else
#include "soh/Enhancements/gameplaystats.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"
#include "soh/Enhancements/game-interactor/vanilla-behavior/PlayerAnimOverride.h"
#endif

// Exercise the production player adapters, steering, collider registration and
// egg launcher with fixture-provided input, floor contacts, and actor storage.
static Player sPlayer;
static PlayState sPlay;
static EnBom sEgg;
static unsigned sEggCount;
static bool sEggPoolFull;
static unsigned sEggErrors;
static unsigned sRollAnimations;
static unsigned sGravityIntegrations;
static unsigned sUpdateRate = 3;
static bool sInterruptRoll;
static bool sCrateWall;
static unsigned sQuakes;
static unsigned sCues[BANJO_SFX_COUNT];
static f32 sWaterSpeedFactor = 1.0f;
static s16 sControlStickAngle;
static f32 sControlStickMagnitude;
static s8 sStickY;
static s8 sStickX;
SaveContext gSaveContext;
#ifndef MM_BUILD_DLL
static s16 sControlStickWorldYaw;
static bool sAssignableEquipment;
static unsigned sAssignableEquipmentUpdates;
#endif

#undef R_UPDATE_RATE
#define R_UPDATE_RATE sUpdateRate

#define HOST_ACTION(action)                         \
    void action(Player* player, PlayState* play) { \
        (void)player;                               \
        (void)play;                                 \
    }

bool BanjoMask_CanControl(const PlayState* play, const Player* player) {
    return player == GET_PLAYER(play);
}

bool BanjoMask_IsEquipped(const PlayState* play, const Player* player) {
    return player == GET_PLAYER(play);
}

bool BanjoMask_IsActionTraceEnabled(void) {
    return false;
}

void BanjoSfx_Play(BanjoSfxCue cue) {
    assert((unsigned)cue < BANJO_SFX_COUNT);
    sCues[cue]++;
}

void lusprintf(const char* file, int32_t line, int32_t level, const char* format, ...) {
    assert(!"Banjo tracing should be disabled by default");
}

s32 BgCheck_EntitySphVsWall1(CollisionContext* context, Vec3f* result, Vec3f* target, Vec3f* start,
                            f32 radius, CollisionPoly** wall, f32 height) {
    assert(context == &sPlay.colCtx && radius >= 12.0f && height == radius);
    assert(start->y == target->y);
    *result = *target;
    if (sCrateWall) {
        result->z = start->z + 5.0f;
    }
    return sCrateWall;
}

u8 Sm64Mario_IsReady(void) {
    return false;
}

u8 Message_GetState(MessageContext* context) {
    return TEXT_STATE_NONE;
}

static void WandWind_Boost(Player* player) {
    (void)player;
}

static void RocBoots_MoveWithGravity(Player* player, void (*integrate)(Actor*)) {
    integrate(&player->actor);
}

static void IntegrateGravity(Actor* actor) {
    assert(actor == &sPlayer.actor);
    actor->velocity.y += actor->gravity;
    actor->world.pos.y += actor->velocity.y * (sUpdateRate * 0.5f);
    if (actor->velocity.y <= 0.0f && actor->world.pos.y <= actor->floorHeight) {
        actor->world.pos.y = actor->floorHeight;
        actor->velocity.y = 0.0f;
        actor->bgCheckFlags |= BGCHECKFLAG_GROUND | BGCHECKFLAG_GROUND_TOUCH;
    }
    sGravityIntegrations++;
}

void DinFireSword_FinishTeardown(PlayState* play) {
    (void)play;
}

s32 FrameAdvance_IsEnabled(PlayState* play) {
    (void)play;
    return false;
}

bool GameInteractor_Should(GIVanillaBehavior behavior, uint32_t result, ...) {
#ifndef MM_BUILD_DLL
    if (behavior == VB_EXECUTE_PLAYER_ACTION_FUNC && result && sAssignableEquipment) {
        // The OoT hook calls the original action itself and returns false to prevent a second call.
        va_list args;
        va_start(args, result);
        Player* player = va_arg(args, Player*);
        va_end(args);
        sAssignableEquipmentUpdates++;
        player->actionFunc(player, &sPlay);
        return false;
    }
#endif
    return result;
}

f32 Math_SinS(s16 angle) {
    return sinf(angle * (3.14159265359f / 32768.0f));
}

f32 Math_CosS(s16 angle) {
    return cosf(angle * (3.14159265359f / 32768.0f));
}

f32 BossRemains_RunSpeedMul(void) {
    return 1.0f;
}

s16 Camera_GetInputDirYaw(Camera* camera) {
    (void)camera;
    return 0;
}

s16 Math_Vec3f_Yaw(Vec3f* from, Vec3f* to) {
    assert(!"The fixture has no focus actor for movement yaw");
    return 0;
}

static void FixtureActorUpdate(Actor* actor, PlayState* play) {
    (void)actor;
    (void)play;
}

#ifdef COMBO_BUILD
static bool sMirrorPrompt;

int MagicMirror_PromptOwnsPlayer(PlayState* play, const Player* player) {
    return sMirrorPrompt;
}
#endif

#ifdef MM_BUILD_DLL
#define HOST_NAME "MM"
#define HOST_AIRBORNE Player_Action_25
#define HOST_LANDING_ROLL Player_Action_26
#define HOST_SPEED(player) ((player).speedXZ)
#define HOST_EGG_SPEED(actor) ((actor).speed)
#define HOST_FLOOR sPlayerFloorType
#define HOST_LIST_FIRST(list) ((list).first)
#define HOST_IN_WATER PLAYER_STATE1_8000000
#define HOST_GRASS ACTOR_OBJ_GRASS_CARRY
#define HOST_LIFT Player_Action_37
#define HOST_THROW Player_Action_42
#define HOST_DROP Player_Action_41
#define HOST_ITEM_GET PLAYER_STATE1_400
#define HOST_ATTACK_DAMAGE(collider) ((collider)->elem.atDmgInfo.damage)
#define HOST_ATTACK_FLAGS(collider) ((collider)->elem.atDmgInfo.dmgFlags)
#ifndef PLAYER_STATE3_PAUSE_ACTION_FUNC
#define PLAYER_STATE3_PAUSE_ACTION_FUNC PLAYER_STATE3_4
#endif

static FloorType sPlayerFloorType;
s16 gNeiHoverTimer;
f32 gFramerateDivisorHalf = 1.5f;
PlayState* gPlayState = &sPlay;
u8 gIvanPossessActive;
typedef s32 FixtureSpawnParams;

void Player_Action_26(Player* player, PlayState* play);

int32_t CVarGetInteger(const char* name, int32_t defaultValue) {
    assert(strcmp(name, "gEnhancements.IvanCoopModeEnabled") == 0);
    return defaultValue;
}

u8 TridentChargeBall_GetFierceDamage(Actor* actor) {
    assert(actor == &sPlayer.actor);
    return 0;
}

u8 DinFireSword_DamageEntry(PlayState* play, Actor* target, const ColliderElement* hitInfo, u32 receiverFlags,
                           u8 vanillaEntry) {
    return vanillaEntry;
}

bool Play_InCsMode(PlayState* play) {
    return false;
}

s32 CustomItems_BlocksMovement(Player* player) {
    return false;
}

bool Player_FriendlyLockOnOrParallel(Player* player) {
    return false;
}

f32 CustomForms_RunSpeedMul(void) {
    return 1.0f;
}

f32 WolfLinkForm_SpeedMultiplier(void) {
    return 1.0f;
}

s32 Player_SetAction(PlayState* play, Player* player, PlayerActionFunc action, s32 flags) {
    player->actionFunc = action;
    return true;
}

void Player_Action_Idle(Player* player, PlayState* play);

void func_80836988(Player* player, PlayState* play) {
    Player_SetAction(play, player, Player_Action_Idle, 0);
}

bool func_8083FE38(Player* player, PlayState* play) {
    if (sInterruptRoll) {
        func_80836988(player, play);
        return true;
    }
    return false;
}

void func_80836AD8(PlayState* play, Player* player) {
    assert(!"The Banjo roll selected Goron setup");
}

s16 Animation_GetLastFrame(void* animation) {
    assert(animation == (PlayerAnimationHeader*)&gPlayerAnim_link_normal_landing_roll_free);
    return 20;
}

void PlayerAnimation_Change(PlayState* play, SkelAnime* skelAnime, PlayerAnimationHeader* animation,
                            f32 speed, f32 firstFrame, f32 lastFrame, u8 mode, f32 morphFrames) {
    assert(play == &sPlay && skelAnime == &sPlayer.skelAnime);
    assert(animation == (PlayerAnimationHeader*)&gPlayerAnim_link_normal_landing_roll_free);
    assert(firstFrame == 0.0f && lastFrame == 20.0f && mode == ANIMMODE_ONCE && morphFrames == 0.0f);
    assert(speed == 1.25f);
    skelAnime->curFrame = firstFrame;
    sRollAnimations++;
}

void Player_Anim_PlayOnceAdjusted(PlayState* play, Player* player, PlayerAnimationHeader* animation) {
    assert(animation == (PlayerAnimationHeader*)&gPlayerAnim_link_normal_jump);
}

static void Player_AnimSfx_PlayFloorJump(Player* player) {
    assert(!"Banjo jump played Zelda's floor cue");
}

static void Player_AnimSfx_PlayVoice(Player* player, u16 sound) {
    assert(!"Banjo jump played Zelda's voice cue");
}

void Player_RequestQuake(PlayState* play, u16 speed, s16 y, s16 duration) {
    assert(play == &sPlay && speed == 27767 && y == 3 && duration == 8);
    sQuakes++;
}

void Actor_SpawnFloorDustRing(PlayState* play, Actor* actor, Vec3f* posXZ, f32 radius, s32 countMinusOne,
                              f32 randAccelWeight, s16 scale, s16 scaleStep, u8 useLighting) {
    assert(play == &sPlay && actor == &sPlayer.actor && posXZ == &actor->world.pos);
}

void Audio_PlaySfx(u16 id) {
    assert(id == NA_SE_SY_ERROR);
    sEggErrors++;
}

#else
#define HOST_NAME "OoT"
#define HOST_AIRBORNE Player_Action_8084411C
#define HOST_LANDING_ROLL Player_Action_Roll
#define HOST_SPEED(player) ((player).linearVelocity)
#define HOST_EGG_SPEED(actor) ((actor).speedXZ)
#define HOST_FLOOR sFloorType
#define HOST_LIST_FIRST(list) ((list).head)
#define HOST_IN_WATER PLAYER_STATE1_IN_WATER
#define HOST_GRASS ACTOR_EN_KUSA
#define HOST_LIFT Player_Action_80846050
#define HOST_THROW Player_Action_80846578
#define HOST_DROP Player_Action_808464B0
#define HOST_ITEM_GET PLAYER_STATE1_GETTING_ITEM
#define HOST_ATTACK_DAMAGE(collider) ((collider)->info.toucher.damage)
#define HOST_ATTACK_FLAGS(collider) ((collider)->info.toucher.dmgFlags)

static s32 sFloorType;
static GameInfo sGameInfo;
GameInfo* gGameInfo = &sGameInfo;
typedef s16 FixtureSpawnParams;

void Player_Action_Roll(Player* player, PlayState* play);

s32 Play_InCsMode(PlayState* play) {
    return false;
}

static bool Beetle_HasFlightCamera(PlayState* play) {
    return false;
}

s32 Player_FriendlyLockOnOrParallel(Player* player) {
    return false;
}

bool TransformMasks_IsTransformedAny(void) {
    return false;
}

f32 MmForm_GetSpeedMultiplier(void) {
    return 1.0f;
}

f32 GerudoMhr_RunSpeedMul(void) {
    return 1.0f;
}

f32 KafeiForm_RunSpeedMul(void) {
    return 1.0f;
}

s32 Player_SetupAction(PlayState* play, Player* player, PlayerActionFunc action, s32 flags) {
    player->actionFunc = action;
    return true;
}

void Player_Action_Idle(Player* player, PlayState* play);

void func_80839F90(Player* player, PlayState* play) {
    Player_SetupAction(play, player, Player_Action_Idle, 0);
}

s32 func_80842964(Player* player, PlayState* play) {
    if (sInterruptRoll) {
        func_80839F90(player, play);
        return true;
    }
    return false;
}

void LinkAnimation_PlayOnceSetSpeed(PlayState* play, SkelAnime* skelAnime, LinkAnimationHeader* animation, f32 speed) {
    assert(play == &sPlay && skelAnime == &sPlayer.skelAnime);
    assert(animation == (LinkAnimationHeader*)&gPlayerAnim_link_normal_landing_roll_free && speed == 1.25f);
    skelAnime->curFrame = 0.0f;
    sRollAnimations++;
}

void Player_AnimPlayOnceAdjusted(PlayState* play, Player* player, LinkAnimationHeader* animation) {
    assert(animation == (LinkAnimationHeader*)&gPlayerAnim_link_normal_jump);
}

void Player_ZeroSpeedXZ(Player* player) {
    player->actor.speedXZ = 0.0f;
    player->linearVelocity = 0.0f;
}

void Player_RequestQuake(PlayState* play, s32 speed, s32 y, s32 duration) {
    assert(play == &sPlay && speed == 27767 && y == 3 && duration == 8);
    sQuakes++;
}

u8 GameInteractor_SecondCollisionUpdate(void) {
    return false;
}

int32_t CVarGetInteger(const char* name, int32_t defaultValue) {
    assert(strstr(name, "RemoveExplosiveLimit") != NULL);
    return defaultValue;
}

void Sfx_PlaySfxCentered(u16 id) {
    assert(id == NA_SE_SY_ERROR);
    sEggErrors++;
}
#endif

void osSyncPrintfUnused(const char* format, ...) {
    assert(!"Unexpected native collision diagnostic");
}

s32 BgCheck_EntityLineTest1(CollisionContext* context, Vec3f* from, Vec3f* to, Vec3f* hit, CollisionPoly** poly,
                           s32 walls, s32 floor, s32 ceiling, s32 oneFace, s32* bgId) {
    assert(context == &sPlay.colCtx && walls && !floor && !ceiling && !oneFace);
    return false;
}

Actor* Actor_Spawn(ActorContext* context, PlayState* play, s16 id, f32 x, f32 y, f32 z, s16 rotX, s16 yaw,
                   s16 rotZ, FixtureSpawnParams params) {
    assert(context == &sPlay.actorCtx && play == &sPlay && id == ACTOR_EN_BOM && rotX == 0 && rotZ == 0);
    if (sEggPoolFull) {
        return NULL;
    }
    memset(&sEgg, 0, sizeof(sEgg));
    sEgg.actor.id = id;
    sEgg.actor.update = FixtureActorUpdate;
    sEgg.actor.world.pos = (Vec3f){ x, y, z };
    sEgg.actor.world.rot.y = yaw;
    sEgg.banjoEggSpawnParam = params;
    sEggCount++;
    return &sEgg.actor;
}

#include "banjo_native_adapters.inc"

static Input StepWithGravity(u32 held, bool integrateGravity) {
    Input* pad = &sPlay.state.input[0];
    const u32 previous = pad->cur.button;
    const u32 press = held & ~previous;
    *pad = (Input){ .cur.button = held, .prev.button = previous, .press.button = press,
                    .rel.button = previous & ~held };
    pad->rel.stick_y = sStickY;
    pad->rel.stick_x = sStickX;
    sPlay.gameplayFrames++;
    CollisionCheck_ClearContext(&sPlay, &sPlay.colChkCtx);
    Player_BanjoBeginInput(&sPlay, &sPlayer);
    if (integrateGravity) {
        Player_BanjoMoveWithGravity(&sPlay, &sPlayer, IntegrateGravity);
    }
    Input input = *pad;
    const bool context = Player_BanjoHasPad(&sPlay, &sPlayer) && Player_BanjoHasContextAction(&sPlay, &sPlayer);
    Player_BanjoFilterTargetInput(&sPlay, &sPlayer, &input);
    Player_BanjoFilterMovementInput(&sPlay, &sPlayer, &input, context);
    sControlStickMagnitude = hypotf(input.rel.stick_x, input.rel.stick_y);
#ifdef MM_BUILD_DLL
    const BanjoCommand command = Player_BanjoUpdateControls(&sPlay, &sPlayer, &input, context);
    if (!Player_BanjoRunCommand(&sPlay, &sPlayer, command)) {
        sPlayer.actionFunc(&sPlayer, &sPlay);
    }
    Player_BanjoDriveMotion(&sPlay, &sPlayer, sControlStickAngle, sControlStickMagnitude);
#else
    sControlStickWorldYaw = sControlStickAngle;
    Player_DispatchAction(&sPlay, &sPlayer, &input, context);
#endif
    Player_BanjoEndInput(&sPlay, &sPlayer);
    assert(pad->cur.button == held && pad->press.button == press && pad->rel.button == (previous & ~held));
    return input;
}

static Input Step(u32 held) {
    return StepWithGravity(held, false);
}

static void IdleOnGround(void) {
    sPlayer.actor.bgCheckFlags = BGCHECKFLAG_GROUND | BGCHECKFLAG_GROUND_TOUCH;
    sPlayer.actor.velocity.y = 0.0f;
    sPlayer.actionFunc = Player_Action_Idle;
    HOST_SPEED(sPlayer) = 0.0f;
}

static BanjoActionPose CurrentPose(void) {
    return BanjoMask_GetActionPose(&sPlay, &sPlayer, NULL);
}

static void CheckHud(BanjoHudLabel a, BanjoHudLabel b, bool forwardEgg) {
    const BanjoHudActions hud = BanjoMask_GetHudActions(&sPlay, &sPlayer);
    assert(hud.active && hud.a == a && hud.b == b && hud.forwardEgg == forwardEgg);
}

static void CheckAttackCylinder(const ColliderCylinder* attack, s16 radius, s16 height, u8 damage) {
    assert(attack->base.actor == &sPlayer.actor && (attack->base.atFlags & AT_TYPE_PLAYER));
    assert(attack->base.shape == COLSHAPE_CYLINDER && attack->dim.radius == radius && attack->dim.height == height);
#ifdef MM_BUILD_DLL
    assert(attack->dim.pos.y == (s16)sPlayer.actor.world.pos.y);
#else
    assert(attack->dim.pos.y == sPlayer.actor.world.pos.y);
#endif
    assert(HOST_ATTACK_DAMAGE(attack) == damage && HOST_ATTACK_FLAGS(attack) == DMG_DEKU_STICK);
}

#ifdef MM_BUILD_DLL
static void CheckStickDamageTable(void) {
    assert(sPlay.colChkCtx.colATCount == 1);
    ColliderCylinder* attack = (ColliderCylinder*)sPlay.colChkCtx.colAT[0];
    DamageTable table = { 0 };
    Actor enemy = { .colChkInfo = { .damageTable = &table } };
    ColliderCylinder receiver = { .base.actor = &enemy, .elem.acDmgInfo.dmgFlags = DMG_DEKU_STICK };
    const struct {
        u8 entry;
        f32 expectedDamage;
    } cases[] = {
        { DMG_ENTRY(3, 0), 1.0f }, // The stick row used by a vulnerable Chuchu or Deku Baba.
        { DMG_ENTRY(0, 0), 0.0f }, // The engine rejects zero damage with no effect.
        { DMG_ENTRY(1, 0), 2.0f }, // Neutral stick multiplier.
    };
    for (unsigned i = 0; i < ARRAY_COUNT(cases); ++i) {
        table.attack[1] = cases[i].entry;
        u32 effect;
        const f32 damage = CollisionCheck_GetDamageAndEffectOnElementAC(&attack->base, &attack->elem,
                                                                         &receiver.base, &receiver.elem, &effect);
        assert(damage == cases[i].expectedDamage && effect == 0);
    }
}
#endif

static void CheckRollAttack(void) {
    assert(sPlay.colChkCtx.colATCount == 1);
    const ColliderCylinder* attack = (const ColliderCylinder*)sPlay.colChkCtx.colAT[0];
    assert(attack != &sPlayer.cylinder);
#ifdef MM_BUILD_DLL
    CheckAttackCylinder(attack, 16, 24, 2);
#else
    CheckAttackCylinder(attack, 16, 24, 1);
#endif
}

static void CheckGroundActions(void) {
    IdleOnGround();
    Step(0);
    CheckHud(BANJO_HUD_JUMP, BANJO_HUD_ROLL, false);
    Actor talker = { .update = FixtureActorUpdate };
    sPlayer.talkActor = &talker;
    assert((Step(BTN_A).press.button & BTN_A) && sPlayer.actionFunc == Player_Action_Idle);
    assert(sPlayer.actor.velocity.y == 0.0f && sCues[BANJO_SFX_JUMP] == 0);
    CheckHud(BANJO_HUD_NONE, BANJO_HUD_ROLL, false);
    sPlayer.talkActor = NULL;

    Step(0);
    sPlayer.doorType = PLAYER_DOORTYPE_HANDLE;
    Step(BTN_R);
    CheckHud(BANJO_HUD_NONE, BANJO_HUD_TOSS_EGG, true);
    assert((Step(BTN_R | BTN_A).press.button & BTN_A) && sPlayer.actionFunc == Player_Action_Idle);
    sPlayer.doorType = PLAYER_DOORTYPE_NONE;

    Step(0);
    sPlayer.interactRangeActor = &talker;
    sPlayer.getItemId = GI_RUPEE_GREEN;
    assert((Step(BTN_A).press.button & BTN_A) && sPlayer.actionFunc == Player_Action_Idle);
    sPlayer.interactRangeActor = NULL;
    sPlayer.getItemId = GI_NONE;

#ifdef COMBO_BUILD
    sMirrorPrompt = true;
    Step(0);
    Step(BTN_A);
    assert(sPlayer.actionFunc == Player_Action_Idle && sCues[BANJO_SFX_JUMP] == 0);
    sMirrorPrompt = false;
#endif

    sPlayer.textboxBtnCooldownTimer = 1;
    Step(BTN_R);
    CheckHud(BANJO_HUD_NONE, BANJO_HUD_NONE, false);
    sPlayer.textboxBtnCooldownTimer = 0;

    Step(0);
    assert(!(Step(BTN_A).press.button & BTN_A) && sPlayer.actionFunc == HOST_AIRBORNE);
    assert(sPlayer.actor.velocity.y > 0.0f && sCues[BANJO_SFX_JUMP] == 1);
    assert(!(sPlayer.actor.bgCheckFlags & (BGCHECKFLAG_GROUND | BGCHECKFLAG_GROUND_TOUCH)));
    float phase;
    assert(BanjoMask_GetActionPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_JUMP && phase == 0.3f);
    const unsigned integrations = sGravityIntegrations;
    const f32 gravity = sPlayer.actor.gravity;
    const f32 launch = sPlayer.actor.velocity.y;
    StepWithGravity(BTN_A, true);
    const f32 heldVelocity = sPlayer.actor.velocity.y;
    StepWithGravity(0, true);
    assert(heldVelocity < launch && heldVelocity - sPlayer.actor.velocity.y > launch - heldVelocity);
    assert(sGravityIntegrations == integrations + 2 && sPlayer.actor.gravity == gravity);
    assert(BanjoMask_GetActionPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_JUMP && phase > 0.3f &&
           sCues[BANJO_SFX_JUMP] == 1);

    IdleOnGround();
    sPlayer.skelAnime.animation = (void*)gPlayerAnim_link_normal_run_jump_end;
    assert(Player_BanjoIsLanding(&sPlayer));
    Step(0);
    assert(CurrentPose() == BANJO_ACTION_JUMP);
    for (unsigned frame = 0; frame < 48; ++frame) {
        Step(0);
    }
    assert(CurrentPose() == BANJO_ACTION_NONE);
    sPlayer.skelAnime.animation = NULL;

    HOST_FLOOR = 7;
    Step(BTN_B);
    assert(sPlayer.actionFunc == Player_Action_Idle && HOST_SPEED(sPlayer) == 0.0f && sCues[BANJO_SFX_ROLL] == 0 &&
           sRollAnimations == 0);

    HOST_FLOOR = 0;
    Step(0);
    assert(CurrentPose() == BANJO_ACTION_NONE);
}

static f32 CheckJumpArc(bool holdA) {
    // Quantize the BK reference launch and acceleration to the fixture's host
    // tick size. The closed form matches stepping velocity before position.
    const f32 dt = (f32)sUpdateRate / 60.0f;
    const f32 referenceGravity = holdA ? 1350.0f : 2700.0f;
    const unsigned riseFrames = (unsigned)(710.0f / (referenceGravity * dt));
    const f32 referenceApex = 0.4f * (riseFrames * 710.0f * dt -
                                    0.5f * referenceGravity * dt * dt * riseFrames * (riseFrames + 1));
    IdleOnGround();
    sPlayer.actor.world.pos.y = 0.0f;
    sPlayer.actor.floorHeight = 0.0f;
    Step(0);
    const unsigned jumps = sCues[BANJO_SFX_JUMP];
    const unsigned flapCues = sCues[BANJO_SFX_KAZOOIE_OUT];
    Step(BTN_A);
    assert(sPlayer.actionFunc == HOST_AIRBORNE && CurrentPose() == BANJO_ACTION_JUMP);

    f32 apex = 0.0f;
    for (unsigned frame = 0; frame * sUpdateRate < 120; ++frame) {
        // Release before the first non-rising frame so glide never replaces the jump.
        StepWithGravity(holdA && frame < riseFrames ? BTN_A : 0, true);
        apex = fmaxf(apex, sPlayer.actor.world.pos.y);
        assert(CurrentPose() == BANJO_ACTION_JUMP);
        if (sPlayer.actor.bgCheckFlags & BGCHECKFLAG_GROUND) {
            break;
        }
    }
    assert((sPlayer.actor.bgCheckFlags & BGCHECKFLAG_GROUND_TOUCH) && sPlayer.actor.world.pos.y == 0.0f);
    assert(fabsf(apex - referenceApex) < 0.001f);
    assert(sCues[BANJO_SFX_JUMP] == jumps + 1 && sCues[BANJO_SFX_KAZOOIE_OUT] == flapCues);
    assert(sBanjoControls.action.jumpStage == (holdA ? BANJO_JUMP_APPROACH_SLOW : BANJO_JUMP_APPROACH_FAST));

    IdleOnGround();
    Step(0);
    assert(CurrentPose() == BANJO_ACTION_JUMP);
    for (unsigned ticks = 0; ticks < 120; ticks += sUpdateRate) {
        Step(0);
    }
    assert(CurrentPose() == BANJO_ACTION_NONE);
    return apex;
}

static void CheckJumpArcs(void) {
    const unsigned updateRates[] = { 1, 3 };
    for (unsigned i = 0; i < ARRAY_COUNT(updateRates); ++i) {
        sUpdateRate = updateRates[i];
        const f32 tappedApex = CheckJumpArc(false);
        const f32 heldApex = CheckJumpArc(true);
        assert(heldApex > tappedApex);
    }
    sUpdateRate = 3;
}

static void StartCommandRoll(void) {
    IdleOnGround();
    Step(0);
    const unsigned cues = sCues[BANJO_SFX_ROLL];
    const unsigned nativeAnimations = sRollAnimations;
    assert(!(Step(BTN_B).press.button & BTN_B) && Player_BanjoIsCommandRoll(&sPlayer));
    assert(HOST_SPEED(sPlayer) > 0.0f && sPlayer.actionFunc != HOST_LANDING_ROLL);
    assert(sCues[BANJO_SFX_ROLL] == cues + 1 && sRollAnimations == nativeAnimations);
    float phase;
    assert(BanjoMask_GetActionPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_ROLL && phase == 0.0f);
#ifdef MM_BUILD_DLL
    CheckStickDamageTable();
#endif
    CheckRollAttack();
}

static void CheckRollClock(void) {
    // The active segment uses 80.11% of a 0.9 s clip. The remaining segment
    // takes 19.89% of 2.5 s, so a roll retires at the first whole tick at or after 73.0944.
    const unsigned updateRates[] = { 1, 3, 4 };
    for (unsigned i = 0; i < ARRAY_COUNT(updateRates); ++i) {
        sUpdateRate = updateRates[i];
        StartCommandRoll();
        const unsigned cues = sCues[BANJO_SFX_ROLL];
        const unsigned nativeAnimations = sRollAnimations;
        float previousPhase = 0.0f;
        f32 previousSpeed = HOST_SPEED(sPlayer);
        unsigned elapsed = sUpdateRate;
        for (; elapsed < 74; elapsed += sUpdateRate) {
            Step(BTN_B);
            float phase;
            assert(BanjoMask_GetActionPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_ROLL);
            assert(phase > previousPhase && phase < 1.0f);
            previousPhase = phase;
            assert(sCues[BANJO_SFX_ROLL] == cues && sRollAnimations == nativeAnimations);
            if (elapsed <= 43) {
                assert(phase < 0.8011f);
                assert(HOST_SPEED(sPlayer) >= previousSpeed);
                CheckRollAttack();
            } else {
                assert(phase > 0.8011f && sPlay.colChkCtx.colATCount == 0);
                assert(HOST_SPEED(sPlayer) < previousSpeed);
            }
            previousSpeed = HOST_SPEED(sPlayer);
        }
        Step(BTN_B);
        assert(CurrentPose() == BANJO_ACTION_NONE && !Player_BanjoIsCommandRoll(&sPlayer));
        assert(sPlay.colChkCtx.colATCount == 0 && sCues[BANJO_SFX_ROLL] == cues);
        Step(BTN_B);
        assert(CurrentPose() == BANJO_ACTION_NONE && sCues[BANJO_SFX_ROLL] == cues);
    }
    sUpdateRate = 3;
}

static void CheckRollExit(void) {
    StartCommandRoll();
    const unsigned jumps = sCues[BANJO_SFX_JUMP];
    Step(BTN_R);
    CheckHud(BANJO_HUD_NONE, BANJO_HUD_NONE, false);
    Step(BTN_R | BTN_A);
    assert(CurrentPose() == BANJO_ACTION_ROLL && sCues[BANJO_SFX_JUMP] == jumps);
    Step(0);
    assert(!(Step(BTN_B | BTN_A).press.button & BTN_A));
    assert(CurrentPose() == BANJO_ACTION_JUMP && sPlayer.actionFunc == HOST_AIRBORNE);
    assert(sPlay.colChkCtx.colATCount == 0 && sCues[BANJO_SFX_JUMP] == jumps + 1);

    StartCommandRoll();
    Actor talker = { .update = FixtureActorUpdate };
    sPlayer.talkActor = &talker;
    assert(Step(BTN_B | BTN_A).press.button & BTN_A);
    assert(CurrentPose() == BANJO_ACTION_NONE && !Player_BanjoIsCommandRoll(&sPlayer));
    assert(sPlay.colChkCtx.colATCount == 0 && sCues[BANJO_SFX_JUMP] == jumps + 1);
    sPlayer.talkActor = NULL;

    StartCommandRoll();
    sPlayer.actor.bgCheckFlags |= BGCHECKFLAG_WALL;
    sPlayer.actor.wallYaw = (s16)(sPlayer.yaw + 0x8000);
    Step(BTN_B);
    assert(CurrentPose() == BANJO_ACTION_NONE && !Player_BanjoIsCommandRoll(&sPlayer));
    assert(sPlay.colChkCtx.colATCount == 0 && HOST_SPEED(sPlayer) == 0.0f);

    StartCommandRoll();
    sInterruptRoll = true;
    Step(BTN_B);
    sInterruptRoll = false;
    assert(CurrentPose() == BANJO_ACTION_NONE && !Player_BanjoIsCommandRoll(&sPlayer));
    assert(sPlay.colChkCtx.colATCount == 0);

    StartCommandRoll();
    sPlay.roomCtx.curRoom.num++;
    Step(BTN_B);
    assert(CurrentPose() == BANJO_ACTION_NONE && !Player_BanjoIsCommandRoll(&sPlayer));
    assert(sPlay.colChkCtx.colATCount == 0);
}

static void CheckNativeLandingRoll(void) {
    IdleOnGround();
    Step(0);
    const unsigned cues = sCues[BANJO_SFX_ROLL];
    const unsigned animations = sRollAnimations;
#ifdef MM_BUILD_DLL
    Player_SetupGroundRoll(&sPlay, &sPlayer, 0.0f);
#else
    Player_SetupGroundRoll(&sPlayer, &sPlay);
#endif
    Step(0);
    assert(sPlayer.actionFunc == HOST_LANDING_ROLL && !Player_BanjoIsCommandRoll(&sPlayer));
    assert(sRollAnimations == animations + 1 && sCues[BANJO_SFX_ROLL] == cues + 1);
    IdleOnGround();
    Step(0);
}

static f32 MovementTarget(void) {
    f32 speed;
    s16 yaw;
    assert(Player_GetMovementSpeedAndYaw(&sPlayer, &speed, &yaw, SPEED_MODE_LINEAR, &sPlay));
    return speed;
}

static void CheckTalonTrot(void) {
    sStickY = 30;
    Step(0);
    const f32 walk = MovementTarget();
    assert(walk > 0.0f && BanjoMask_UsesStrideSfx(&sPlay, &sPlayer));
    sStickY = 60;
    Step(0);
    const f32 run = MovementTarget();
    assert(run > walk && BanjoMask_UsesStrideSfx(&sPlay, &sPlayer));
    const Input saved = sPlay.state.input[0];
    sPlay.gameplayFrames++;
    sPlay.state.input[0].cur.button = BTN_L | BTN_Z;
    Player_BanjoBeginInput(&sPlay, &sPlayer);
    assert(BanjoMask_IsTalonTrotting(&sPlay, &sPlayer) && BanjoMask_OwnsCameraShoulder(&sPlay, &sPlayer));
    assert(fabsf(MovementTarget() - run * BANJO_TALON_SPEED_MULTIPLIER) < 0.001f);
    Player_BanjoEndInput(&sPlay, &sPlayer);
    sPlay.state.input[0] = saved;
    assert(!(Step(BTN_L | BTN_Z).cur.button & (BTN_L | BTN_Z)));
    assert(BanjoMask_IsTalonTrotting(&sPlay, &sPlayer) && BanjoMask_OwnsCameraShoulder(&sPlay, &sPlayer));
    assert(fabsf(MovementTarget() - run * BANJO_TALON_SPEED_MULTIPLIER) < 0.001f);
    CheckHud(BANJO_HUD_FLY, BANJO_HUD_ROLL, false);
    Step(0);
    assert(!BanjoMask_IsTalonTrotting(&sPlay, &sPlayer) && !BanjoMask_OwnsCameraShoulder(&sPlay, &sPlayer));
    assert(fabsf(MovementTarget() - run) < 0.001f);

    assert(Step(BTN_R).rel.stick_y == 0 && CurrentPose() == BANJO_ACTION_CROUCH);
    assert(Step(BTN_R | BTN_CLEFT).rel.stick_y == sStickY);
    assert(BanjoMask_IsTalonTrotting(&sPlay, &sPlayer) && CurrentPose() == BANJO_ACTION_NONE);
    assert(fabsf(MovementTarget() - run * BANJO_TALON_SPEED_MULTIPLIER) < 0.001f);
    assert(Step(BTN_R).rel.stick_y == sStickY && BanjoMask_IsTalonTrotting(&sPlay, &sPlayer));
    CheckHud(BANJO_HUD_JUMP, BANJO_HUD_ROLL, false);
    Step(0);
    assert(!BanjoMask_IsTalonTrotting(&sPlay, &sPlayer));
    sStickY = 0;
}

static void CheckFlapAndGlide(void) {
    IdleOnGround();
    Step(BTN_A);
    Step(0);
    CheckHud(BANJO_HUD_FLAP, BANJO_HUD_NONE, false);
    sPlayer.actor.velocity.y = -5.0f;
    assert(!(Step(BTN_A).press.button & BTN_A));
    assert(CurrentPose() == BANJO_ACTION_FLAP_ENTER && sPlayer.actor.velocity.y == 0.0f);
    assert(sCues[BANJO_SFX_KAZOOIE_OUT] == 1);
    CheckHud(BANJO_HUD_GLIDE, BANJO_HUD_NONE, false);
    for (unsigned elapsed = R_UPDATE_RATE; elapsed < BANJO_FLAP_TICKS + R_UPDATE_RATE; elapsed += R_UPDATE_RATE) {
        Step(BTN_A);
        if (elapsed >= BANJO_FLAP_DEPLOY_TICKS && elapsed < BANJO_FLAP_DEPLOY_TICKS + R_UPDATE_RATE) {
            assert(CurrentPose() == BANJO_ACTION_FLAP && sPlayer.actor.velocity.y == BANJO_FLAP_LAUNCH_SPEED);
        }
    }
    assert(CurrentPose() == BANJO_ACTION_NONE);
    assert(sCues[BANJO_SFX_FLAP] == 1 && sCues[BANJO_SFX_FLAP_EFFORT] > 0);
    Step(BTN_A);
    assert(CurrentPose() == BANJO_ACTION_NONE && sCues[BANJO_SFX_KAZOOIE_OUT] == 1);

    IdleOnGround();
    Step(0);
    Step(BTN_A);
    Step(BTN_A);
    assert(CurrentPose() == BANJO_ACTION_JUMP);
    sPlayer.actor.velocity.y = -0.5f;
    Step(BTN_A);
    assert(CurrentPose() == BANJO_ACTION_FLAP_ENTER && sCues[BANJO_SFX_KAZOOIE_OUT] == 2);
    assert(sPlayer.actor.velocity.y == 0.0f);
    for (unsigned elapsed = 0; elapsed < 48; elapsed += R_UPDATE_RATE) {
        Step(0);
    }
    assert(CurrentPose() == BANJO_ACTION_FLAP);
    CheckHud(BANJO_HUD_NONE, BANJO_HUD_NONE, false);
}

static void CheckWingMoveHeights(void) {
    for (unsigned rate = 1; rate <= 3; rate++) {
        sUpdateRate = rate;
        IdleOnGround();
        sPlayer.actor.world.pos.y = 0.0f;
        sPlayer.actor.floorHeight = 0.0f;
        Step(0);
        Step(BTN_A);
        StepWithGravity(0, true);
        for (unsigned frame = 0; sPlayer.actor.velocity.y > 0.0f; frame++) {
            assert(frame < 60);
            StepWithGravity(0, true);
        }
        StepWithGravity(BTN_A, true);
        assert(CurrentPose() == BANJO_ACTION_FLAP_ENTER && sPlayer.actor.velocity.y == 0.0f);
        for (unsigned frame = 0; CurrentPose() == BANJO_ACTION_FLAP_ENTER; frame++) {
            assert(frame < 20);
            StepWithGravity(BTN_A, true);
        }
        assert(CurrentPose() == BANJO_ACTION_FLAP && sPlayer.actor.velocity.y == BANJO_FLAP_LAUNCH_SPEED);
        const float wingHeight = sPlayer.actor.world.pos.y;
        float wingApex = wingHeight;
        for (unsigned frame = 0; sPlayer.actor.velocity.y > 0.0f; frame++) {
            assert(frame < 20);
            StepWithGravity(BTN_A, true);
            wingApex = fmaxf(wingApex, sPlayer.actor.world.pos.y);
        }
        assert(wingApex - wingHeight > 11.0f && wingApex - wingHeight < 15.0f);

        IdleOnGround();
        sPlayer.actor.world.pos.y = 0.0f;
        Step(0);
        Step(BTN_R);
        CheckHud(BANJO_HUD_BACKFLIP, BANJO_HUD_TOSS_EGG, true);
        const unsigned launchCues = sCues[BANJO_SFX_FLIP_LAUNCH];
        const unsigned swipeCues = sCues[BANJO_SFX_FLIP_SWIPE];
        StepWithGravity(BTN_R | BTN_A, true);
        assert(CurrentPose() == BANJO_ACTION_FLIP_ENTER && sPlayer.actionFunc == Player_Action_Idle);
        CheckHud(BANJO_HUD_NONE, BANJO_HUD_NONE, false);
        unsigned elapsed = 0;
        while (sPlayer.actor.bgCheckFlags & BGCHECKFLAG_GROUND) {
            StepWithGravity(BTN_A, true);
            elapsed += rate;
            assert(CurrentPose() == BANJO_ACTION_FLIP_ENTER && elapsed < 30);
        }
        assert(elapsed >= BANJO_FLIP_LAUNCH_TICKS && elapsed < BANJO_FLIP_LAUNCH_TICKS + rate);
        assert(sPlayer.actor.velocity.y == BANJO_FLIP_LAUNCH_SPEED && sCues[BANJO_SFX_FLIP_LAUNCH] == launchCues + 1);
        float flipApex = 0.0f;
        for (unsigned frame = 0; CurrentPose() == BANJO_ACTION_FLIP_ENTER; frame++) {
            assert(frame < 120);
            StepWithGravity(BTN_A, true);
            flipApex = fmaxf(sPlayer.actor.world.pos.y, flipApex);
        }
        assert(CurrentPose() == BANJO_ACTION_FLIP_HOLD && flipApex > 131.0f && flipApex < 142.0f);
        assert(sCues[BANJO_SFX_FLIP_SWIPE] == swipeCues + 1);
        const bool keepWingsOut = rate == 2;
        if (!keepWingsOut) {
            StepWithGravity(0, true);
            assert(CurrentPose() == BANJO_ACTION_FLIP_EXIT);
        }
        for (unsigned frame = 0; !(sPlayer.actor.bgCheckFlags & BGCHECKFLAG_GROUND); frame++) {
            assert(frame < 120);
            StepWithGravity(keepWingsOut ? BTN_A : 0, true);
        }
        assert(CurrentPose() == (keepWingsOut ? BANJO_ACTION_FLIP_LAND : BANJO_ACTION_FLIP_LAND_TUCKED));
        for (unsigned ticks = 0; ticks < BANJO_FLIP_LAND_TICKS; ticks += rate) {
            StepWithGravity(0, true);
        }
        assert(CurrentPose() == BANJO_ACTION_NONE);
        printf("PASS %s at update rate %u: Feathery Flap gained %.2f after deployment, Flap Flip reached %.2f\n",
               HOST_NAME, rate, wingApex - wingHeight, flipApex);
    }
    sUpdateRate = 3;

    IdleOnGround();
    Step(0);
    sPlayer.doorType = PLAYER_DOORTYPE_HANDLE;
    assert(Step(BTN_R | BTN_A).press.button & BTN_A);
    assert(CurrentPose() == BANJO_ACTION_NONE);
    sPlayer.doorType = PLAYER_DOORTYPE_NONE;
    Step(BTN_R);
    Step(BTN_R | BTN_A);
    assert(CurrentPose() == BANJO_ACTION_FLIP_ENTER);
    sPlayer.stateFlags1 |= HOST_IN_WATER;
    Step(BTN_R | BTN_A);
    assert(CurrentPose() == BANJO_ACTION_NONE);
    sPlayer.stateFlags1 &= ~HOST_IN_WATER;

    IdleOnGround();
    Step(0);
    Step(BTN_A);
    Step(0);
    Step(BTN_A);
    sPlayer.actor.bgCheckFlags |= BGCHECKFLAG_CEILING;
    for (unsigned frame = 0; CurrentPose() == BANJO_ACTION_FLAP_ENTER; frame++) {
        assert(frame < 20);
        Step(BTN_A);
    }
    assert(CurrentPose() == BANJO_ACTION_FLAP && sPlayer.actor.velocity.y <= 0.0f);
    IdleOnGround();
}

static void CheckAirAttack(s16 radius, s16 height, u8 damage) {
    assert(sPlay.colChkCtx.colATCount == 1);
    const ColliderCylinder* attack = (const ColliderCylinder*)sPlay.colChkCtx.colAT[0];
    assert(attack != &sPlayer.cylinder);
    CheckAttackCylinder(attack, radius, height, damage);
}

static void CheckFlightAndDart(void) {
    IdleOnGround();
    sPlayer.actor.world.pos = (Vec3f){ 10.0f, 30.0f, 50.0f };
    sPlayer.actor.floorHeight = 0.0f;
    Step(BTN_L | BTN_A);
    assert(sPlayer.actionFunc == HOST_AIRBORNE && CurrentPose() == BANJO_ACTION_FLIGHT);
    assert(sPlayer.actor.velocity.y == BANJO_FLIGHT_LAUNCH_SPEED);
    assert(BanjoMask_OwnsCameraShoulder(&sPlay, &sPlayer) && !BanjoMask_IsTalonTrotting(&sPlay, &sPlayer));
    assert(sCues[BANJO_SFX_FLIGHT_LIFTOFF] == 1 && sCues[BANJO_SFX_FLIGHT_WING] == 1);
    CheckHud(BANJO_HUD_NONE, BANJO_HUD_NONE, false);
    for (unsigned frame = 0; sBanjoControls.action.flightLaunching; frame++) {
        assert(frame < 35);
        StepWithGravity(0, true);
        assert(CurrentPose() == BANJO_ACTION_FLIGHT);
    }
    assert(sPlayer.actor.world.pos.y > 200.0f && HOST_SPEED(sPlayer) == BANJO_FLIGHT_CRUISE_SPEED);
    CheckHud(BANJO_HUD_CLIMB, BANJO_HUD_DART, false);

    const s16 yaw = sPlayer.yaw;
    sStickX = 60;
    StepWithGravity(0, true);
    const s16 turn = (s16)(sPlayer.yaw - yaw);
    assert(turn > 0);
    const s16 yawBeforeSharpTurn = sPlayer.yaw;
    assert((StepWithGravity(BTN_Z, true).cur.button & BTN_Z) == 0);
    assert((s16)(sPlayer.yaw - yawBeforeSharpTurn) == 2 * turn);

    sStickX = 0;
    sStickY = 60;
    for (unsigned i = 0; i < 7; i++) {
        StepWithGravity(0, true);
    }
    float pitch;
    float roll;
    assert(BanjoMask_GetFlightAttitude(&sPlay, &sPlayer, &pitch, &roll));
    assert(pitch > 1.0f && fabsf(roll) < 0.01f && sPlayer.actor.velocity.y < -2.0f);

    sStickY = 0;
    StepWithGravity(BTN_A, true);
    assert(sPlayer.actor.velocity.y >= 400.0f * BANJO_ACTOR_SPEED);
    sPlayer.actor.bgCheckFlags = BGCHECKFLAG_CEILING;
    StepWithGravity(BTN_A, true);
    assert(sPlayer.actor.velocity.y <= 0.0f && sBanjoControls.action.flightBoostTicks == 0);
    CheckHud(BANJO_HUD_NONE, BANJO_HUD_NONE, false);
    sPlayer.actor.bgCheckFlags = 0;

    sStickY = -60;
    for (unsigned i = 0; i < 12; i++) {
        StepWithGravity(0, true);
    }
    assert(BanjoMask_GetFlightAttitude(&sPlay, &sPlayer, &pitch, &roll) && pitch < -0.40f);
    const s16 heading = sPlayer.yaw;
    sStickX = -60;
    StepWithGravity(BTN_B, true);
    assert(CurrentPose() == BANJO_ACTION_DART && sPlayer.yaw == heading && sPlay.colChkCtx.colATCount == 0);
    assert(HOST_SPEED(sPlayer) == 0.0f);
    assert(sCues[BANJO_SFX_DART] == 1);
    for (unsigned ticks = 0; ticks < BANJO_DART_WINDUP_TICKS; ticks += R_UPDATE_RATE) {
        StepWithGravity(0, true);
    }
    assert(sPlayer.yaw == heading && sPlayer.actor.velocity.y > 0.0f);
    assert(fabsf(hypotf(HOST_SPEED(sPlayer), sPlayer.actor.velocity.y) - BANJO_FLIGHT_DART_SPEED) < 0.001f);
#ifdef MM_BUILD_DLL
    CheckStickDamageTable();
    CheckAirAttack(18, 36, 2);
#else
    CheckAirAttack(18, 36, 1);
#endif
    sPlayer.actor.bgCheckFlags = BGCHECKFLAG_WALL;
    StepWithGravity(0, true);
    assert(CurrentPose() == BANJO_ACTION_FLIGHT && sPlay.colChkCtx.colATCount == 0);
    assert(sCues[BANJO_SFX_DART] == 1);
    CheckHud(BANJO_HUD_CLIMB, BANJO_HUD_NONE, false);

    sStickX = 0;
    sStickY = 0;
    sPlayer.actor.bgCheckFlags = 0;
    Step(BTN_B);
    assert(CurrentPose() == BANJO_ACTION_FLIGHT && sCues[BANJO_SFX_DART] == 1);
    for (unsigned ticks = 0; ticks < BANJO_FLIGHT_DART_COOLDOWN_TICKS; ticks += R_UPDATE_RATE) {
        Step(0);
    }
    Step(BTN_B);
    assert(CurrentPose() == BANJO_ACTION_DART && sCues[BANJO_SFX_DART] == 2);
    for (unsigned ticks = 0; ticks < BANJO_DART_TICKS; ticks += R_UPDATE_RATE) {
        Step(0);
    }
    assert(CurrentPose() == BANJO_ACTION_FLIGHT);

    IdleOnGround();
    Step(BTN_A);
    assert(CurrentPose() == BANJO_ACTION_NONE && !BanjoMask_OwnsCameraShoulder(&sPlay, &sPlayer));
    assert(!BanjoMask_GetFlightAttitude(&sPlay, &sPlayer, &pitch, &roll));
}

static void CheckGroundPound(void) {
    for (unsigned rate = 1; rate <= 3; ++rate) {
        sUpdateRate = rate;
        IdleOnGround();
        sPlayer.actor.world.pos.y = sPlayer.actor.floorHeight = 0.0f;
        const unsigned fallCues = sCues[BANJO_SFX_POUND_FALL];
        const unsigned impactCues = sCues[BANJO_SFX_POUND_IMPACT];
        const unsigned quakes = sQuakes;
        Step(0);
        Step(BTN_A);
        sPlayer.actor.world.pos.y = 48.0f;
        Step(BTN_R);
        assert(CurrentPose() == BANJO_ACTION_POUND && HOST_SPEED(sPlayer) == 0.0f);
        assert(sPlayer.actor.velocity.y + sPlayer.actor.gravity == 0.0f);
        assert(sCues[BANJO_SFX_POUND_FALL] == fallCues && sPlay.colChkCtx.colATCount == 0);
        for (unsigned ticks = 0; ticks < BANJO_POUND_WINDUP_TICKS; ticks += rate) {
            StepWithGravity(0, true);
        }
        assert(sPlayer.actor.velocity.y + sPlayer.actor.gravity == -17.0f);
        assert(sCues[BANJO_SFX_POUND_FALL] == fallCues + 1 && sCues[BANJO_SFX_POUND_IMPACT] == impactCues);
        for (unsigned frame = 0; CurrentPose() == BANJO_ACTION_POUND; ++frame) {
            assert(frame < 30 && sPlay.colChkCtx.colATCount == 0);
            StepWithGravity(0, true);
        }
        assert(CurrentPose() == BANJO_ACTION_POUND_IMPACT && sPlayer.fallDistance == 0);
        assert(sPlayer.actor.world.pos.y == 0.0f && sPlayer.actor.velocity.y == 0.0f);
        assert(sCues[BANJO_SFX_POUND_IMPACT] == impactCues + 1 && sQuakes == quakes + 1);
        CheckAirAttack(42, 20, 2);

        // The native landing action may return control to grounded locomotion before the rebound.
        IdleOnGround();
        for (unsigned ticks = rate; ticks < BANJO_POUND_IMPACT_TICKS; ticks += rate) {
            StepWithGravity(0, true);
            assert(CurrentPose() == BANJO_ACTION_POUND_IMPACT && sPlayer.actor.world.pos.y == 0.0f);
            assert(sPlay.colChkCtx.colATCount == 0);
        }
        StepWithGravity(0, true);
        assert(CurrentPose() == BANJO_ACTION_POUND_REBOUND && sPlayer.actor.velocity.y == BANJO_POUND_REBOUND_SPEED);
        assert(!(sPlayer.actor.bgCheckFlags & BGCHECKFLAG_GROUND));
        StepWithGravity(BTN_R, true);
        assert(CurrentPose() == BANJO_ACTION_POUND_REBOUND);
        float apex = 0.0f;
        for (unsigned frame = 0; CurrentPose() == BANJO_ACTION_POUND_REBOUND; ++frame) {
            assert(frame < 55 && sPlay.colChkCtx.colATCount == 0);
            apex = fmaxf(apex, sPlayer.actor.world.pos.y);
            StepWithGravity(0, true);
        }
        assert(apex > 42.0f && apex < 51.0f);
        assert(CurrentPose() == BANJO_ACTION_POUND_LAND && sPlayer.fallDistance == 0);
        assert(sPlayer.actor.world.pos.y == 0.0f && sPlay.colChkCtx.colATCount == 0);
        IdleOnGround();
        for (unsigned ticks = 0; ticks < BANJO_POUND_LAND_TICKS; ticks += rate) {
            StepWithGravity(0, true);
        }
        assert(CurrentPose() == BANJO_ACTION_NONE && sCues[BANJO_SFX_POUND_IMPACT] == impactCues + 1);
        assert(sQuakes == quakes + 1 && sPlay.colChkCtx.colATCount == 0);
        printf("PASS %s at update rate %u: Beak Buster rebounded %.2f with one impact\n", HOST_NAME, rate, apex);
    }
    sUpdateRate = 3;
}

static void FinishEggWindup(void) {
    for (unsigned ticks = 0; ticks < BANJO_EGG_RELEASE_TICKS; ticks += R_UPDATE_RATE) {
        Step(BTN_R);
    }
}

static void RecoverFromEgg(void) {
    const unsigned releaseTick = R_UPDATE_RATE * ((BANJO_EGG_RELEASE_TICKS + R_UPDATE_RATE - 1) / R_UPDATE_RATE);
    for (unsigned ticks = releaseTick; ticks < BANJO_EGG_TOTAL_TICKS; ticks += R_UPDATE_RATE) {
        Step(BTN_R);
    }
    assert(CurrentPose() == BANJO_ACTION_CROUCH);
}

static void CheckCrouchAndEggs(void) {
    IdleOnGround();
    sStickY = 60;
    HOST_SPEED(sPlayer) = 6.0f;
    sPlayer.actor.shape.rot.y = 0;
    assert(Step(BTN_R).rel.stick_y == 0);
    assert(CurrentPose() == BANJO_ACTION_CROUCH && HOST_SPEED(sPlayer) == 0.0f);
    CheckHud(BANJO_HUD_BACKFLIP, BANJO_HUD_TOSS_EGG, true);

    Step(BTN_R | BTN_CUP);
    assert(CurrentPose() == BANJO_ACTION_EGG_FORWARD && sEggCount == 0);
    CheckHud(BANJO_HUD_NONE, BANJO_HUD_NONE, false);
    FinishEggWindup();
    assert(sEggCount == 1 && sEgg.banjoEggSpawnParam == BOMB_SPAWN_BANJO_FORWARD_EGG);
    assert(sEgg.actor.world.rot.y == 0 && HOST_EGG_SPEED(sEgg.actor) == 15.0f && sEgg.actor.velocity.y == 0.6f);
    assert(sCues[BANJO_SFX_FORWARD_WINDUP] == 1 && sCues[BANJO_SFX_FORWARD_EGG] == 1);
    RecoverFromEgg();
    CheckHud(BANJO_HUD_BACKFLIP, BANJO_HUD_TOSS_EGG, true);

    Step(BTN_R | BTN_B);
    assert(CurrentPose() == BANJO_ACTION_EGG && sEggCount == 1);
    CheckHud(BANJO_HUD_NONE, BANJO_HUD_NONE, false);
    FinishEggWindup();
    assert(sEggCount == 2 && sEgg.banjoEggSpawnParam == BOMB_SPAWN_BANJO_EGG);
    assert(sEgg.actor.world.rot.y == -0x8000 && HOST_EGG_SPEED(sEgg.actor) == 7.0f && sEgg.actor.velocity.y == 4.0f);
    assert(sCues[BANJO_SFX_REAR_EGG] == 1);
    RecoverFromEgg();

    sEggPoolFull = true;
    Step(BTN_R | BTN_CUP);
    FinishEggWindup();
    assert(sEggCount == 2 && sEggErrors == 1 && sCues[BANJO_SFX_FORWARD_EGG] == 1);
    sEggPoolFull = false;
    RecoverFromEgg();
    assert(Step(0).rel.stick_y == sStickY && CurrentPose() == BANJO_ACTION_NONE);
    sStickY = 0;
}

#ifndef MM_BUILD_DLL
static void CheckAssignableEquipment(void) {
    sAssignableEquipment = true;
    IdleOnGround();
    Step(0);
    assert(sAssignableEquipmentUpdates == 1);
    CheckHud(BANJO_HUD_JUMP, BANJO_HUD_ROLL, false);
    const unsigned jumps = sCues[BANJO_SFX_JUMP];
    Step(BTN_A);
    assert(CurrentPose() == BANJO_ACTION_JUMP && sCues[BANJO_SFX_JUMP] == jumps + 1);
    assert(sAssignableEquipmentUpdates == 1);

    IdleOnGround();
    Step(0);
    const unsigned rolls = sCues[BANJO_SFX_ROLL];
    Step(BTN_B);
    assert(CurrentPose() == BANJO_ACTION_ROLL && sCues[BANJO_SFX_ROLL] == rolls + 1);
    const unsigned updates = sAssignableEquipmentUpdates;
    Step(0);
    assert(CurrentPose() == BANJO_ACTION_ROLL && sAssignableEquipmentUpdates == updates + 1);
    assert(HOST_SPEED(sPlayer) > 0.0f);

    IdleOnGround();
    const unsigned eggs = sEggCount;
    Step(BTN_R);
    CheckHud(BANJO_HUD_BACKFLIP, BANJO_HUD_TOSS_EGG, true);
    Step(BTN_R | BTN_CUP);
    assert(CurrentPose() == BANJO_ACTION_EGG_FORWARD);
    FinishEggWindup();
    assert(sEggCount == eggs + 1 && sEgg.banjoEggSpawnParam == BOMB_SPAWN_BANJO_FORWARD_EGG);

    RecoverFromEgg();
    Step(BTN_R | BTN_B);
    assert(CurrentPose() == BANJO_ACTION_EGG);
    FinishEggWindup();
    assert(sEggCount == eggs + 2 && sEgg.banjoEggSpawnParam == BOMB_SPAWN_BANJO_EGG);

    RecoverFromEgg();
    IdleOnGround();
    Step(0);
    Step(BTN_R);
    assert(!(Step(BTN_R | BTN_A).press.button & BTN_A));
    float phase;
    assert(BanjoMask_GetActionPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_FLIP_ENTER && phase == 0.0f);
    Step(BTN_A);
    assert(BanjoMask_GetActionPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_FLIP_ENTER && phase > 0.0f);
    sAssignableEquipment = false;
    puts("PASS OoT A/B prompts, jump, roll, backflip, and both Blue Eggs with Assignable Tunics and Boots enabled");
}
#endif

static void CheckInterruptedActions(void) {
    IdleOnGround();
    Step(BTN_L | BTN_A);
    assert(CurrentPose() == BANJO_ACTION_FLIGHT);
    sPlay.roomCtx.curRoom.num++;
    Step(BTN_L);
    assert(CurrentPose() == BANJO_ACTION_NONE && sPlay.colChkCtx.colATCount == 0);

    const unsigned impactCues = sCues[BANJO_SFX_POUND_IMPACT];
    Step(BTN_R);
    assert(CurrentPose() == BANJO_ACTION_POUND);
    sPlayer.stateFlags1 |= HOST_IN_WATER;
    Step(BTN_R);
    assert(CurrentPose() == BANJO_ACTION_NONE && sPlay.colChkCtx.colATCount == 0);
    assert(sCues[BANJO_SFX_POUND_IMPACT] == impactCues && !BanjoMask_UsesStrideSfx(&sPlay, &sPlayer));
    sPlayer.stateFlags1 &= ~HOST_IN_WATER;

    IdleOnGround();
    const unsigned rolls = sCues[BANJO_SFX_ROLL];
    sPlay.transitionTrigger = TRANS_TRIGGER_START;
    assert(Step(BTN_B).press.button & BTN_B);
    assert(CurrentPose() == BANJO_ACTION_NONE && sCues[BANJO_SFX_ROLL] == rolls);
    sPlay.transitionTrigger = TRANS_TRIGGER_OFF;
}

static void CheckNativeCarry(void) {
    IdleOnGround();
    Step(0);
    Actor prop = { .id = HOST_GRASS, .update = FixtureActorUpdate, .flags = ACTOR_FLAG_THROW_ONLY };
    const float socket[3] = { 8.0f, 45.0f, 10.0f };
    float phase;
    sPlayer.interactRangeActor = &prop;
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_NONE);

    sPlayer.stateFlags1 |= PLAYER_STATE1_CARRYING_ACTOR;
    sPlayer.actionFunc = HOST_LIFT;
    sPlayer.skelAnime.curFrame = 2.0f;
    sPlayer.skelAnime.endFrame = 10.0f;
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_CARRY_LIFT && phase == 0.2f);
    BanjoMask_SyncCarrySocket(&sPlay, &sPlayer, socket);
    assert(prop.parent == NULL && prop.world.pos.y == 0.0f);

    prop.parent = &sPlayer.actor;
    sPlayer.heldActor = &prop;
    sPlayer.actor.shape.rot.y = 110;
#ifdef MM_BUILD_DLL
    sPlayer.leftHandWorld.rot.y = 30;
#else
    sPlayer.unk_3BC.y = 30;
#endif
    BanjoMask_SyncCarrySocket(&sPlay, &sPlayer, socket);
    assert(prop.world.pos.x == 8.0f && prop.world.pos.y == 45.0f && prop.world.pos.z == 10.0f);
    assert(prop.world.rot.y == 140 && prop.shape.rot.y == 140 && prop.parent == &sPlayer.actor);

    IdleOnGround();
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, NULL) == BANJO_ACTION_CARRY_IDLE);
    HOST_SPEED(sPlayer) = 3.0f;
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, NULL) == BANJO_ACTION_CARRY_WALK);
    const Input carryInput = Step(BTN_A | BTN_B);
    assert((carryInput.press.button & (BTN_A | BTN_B)) == (BTN_A | BTN_B));
    assert(CurrentPose() == BANJO_ACTION_NONE);

    sPlayer.actionFunc = HOST_THROW;
    sPlayer.skelAnime.curFrame = 3.0f;
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_CARRY_THROW && phase == 0.35f);
    sPlayer.heldActor = NULL;
    sPlayer.stateFlags1 &= ~PLAYER_STATE1_CARRYING_ACTOR;
    prop.parent = NULL;
    prop.world.pos.y = 72.0f;
    sPlayer.skelAnime.curFrame = 7.0f;
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_CARRY_THROW && phase > 0.35f);
    BanjoMask_SyncCarrySocket(&sPlay, &sPlayer, socket);
    assert(prop.world.pos.y == 72.0f && prop.parent == NULL);

    prop.id = ACTOR_OBJ_KIBAKO;
    prop.parent = &sPlayer.actor;
    sPlayer.heldActor = &prop;
    sPlayer.stateFlags1 |= PLAYER_STATE1_CARRYING_ACTOR;
    sPlayer.actionFunc = HOST_DROP;
    sPlayer.skelAnime.curFrame = 2.0f;
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_CARRY_DROP && phase == 0.5f);
    sPlayer.skelAnime.curFrame = 4.0f;
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, &phase) == BANJO_ACTION_CARRY_DROP && phase == 0.0f);

    // Only the handoff moves the crate clear. The wall resolver may reduce that clearance.
    sPlayer.actor.world.pos = (Vec3f){ 0.0f, 0.0f, 0.0f };
    sPlayer.actor.shape.rot.y = 0;
    sPlayer.cylinder.dim.radius = 12;
    const float lastDropSocket[3] = { 0.0f, 9.0f, 1.0f };
    BanjoMask_SyncCarrySocket(&sPlay, &sPlayer, lastDropSocket);
    assert(prop.world.pos.y == 9.0f && prop.world.pos.z == 1.0f);
    sPlay.gameplayFrames++;
    Player_BanjoPlaceDroppedCrate(&sPlay, &sPlayer, &prop);
    assert(prop.world.pos.y == 9.0f && prop.world.pos.z >= 28.0f && prop.parent == &sPlayer.actor);
    sCrateWall = true;
    BanjoMask_SyncCarrySocket(&sPlay, &sPlayer, lastDropSocket);
    sPlay.gameplayFrames++;
    Player_BanjoPlaceDroppedCrate(&sPlay, &sPlayer, &prop);
    assert(prop.world.pos.y == 9.0f && prop.world.pos.z == 5.0f);
    sCrateWall = false;
    sPlay.gameplayFrames += 2;
    Player_BanjoPlaceDroppedCrate(&sPlay, &sPlayer, &prop);
    assert(prop.world.pos.z == 5.0f);
    prop.world.pos.y = 72.0f;

    sPlayer.stateFlags1 |= HOST_ITEM_GET;
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, NULL) == BANJO_ACTION_NONE);
    BanjoMask_SyncCarrySocket(&sPlay, &sPlayer, socket);
    assert(prop.world.pos.y == 72.0f);
    sPlayer.stateFlags1 &= ~HOST_ITEM_GET;
    prop.id = ACTOR_EN_ARROW;
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, NULL) == BANJO_ACTION_NONE);
    prop.id = ACTOR_EN_ISHI;
    prop.params = 1;
    assert(BanjoMask_GetCarryPose(&sPlay, &sPlayer, NULL) == BANJO_ACTION_NONE);
    BanjoMask_SyncCarrySocket(&sPlay, &sPlayer, socket);
    assert(prop.world.pos.y == 72.0f);

    sPlayer.interactRangeActor = NULL;
    sPlayer.heldActor = NULL;
    sPlayer.stateFlags1 &= ~PLAYER_STATE1_CARRYING_ACTOR;
    IdleOnGround();
    Step(0);
}

static void CheckInteractionPoses(void) {
    Player player = { 0 };
    float phase = 0.0f;
#ifdef MM_BUILD_DLL
    const PlayerActionFunc door = Player_Action_36;
    const PlayerActionFunc item = Player_Action_65;
    player.stateFlags1 = PLAYER_STATE1_TALKING;
#else
    const PlayerActionFunc door = Player_Action_80845EF8;
    const PlayerActionFunc item = Player_Action_8084E6D4;
    player.stateFlags1 = PLAYER_STATE1_TALKING | PLAYER_STATE1_IN_CUTSCENE;
#endif
    player.actionFunc = Player_Action_Talk;
    assert(BanjoHostInteraction(&player, &phase) == BANJO_ACTION_WAIT);
    player.actionFunc = Player_Action_WaitForPutAway;
    assert(BanjoHostInteraction(&player, &phase) == BANJO_ACTION_NONE);
    player.afterPutAwayFunc = Player_SetupTalk;
    assert(BanjoHostInteraction(&player, &phase) == BANJO_ACTION_WAIT);

    player.actionFunc = door;
    player.doorDirection = -1;
    player.skelAnime.animLength = 51.0f;
    player.skelAnime.curFrame = 15.0f;
    assert(BanjoHostInteraction(&player, &phase) == BANJO_ACTION_DOOR_LEFT && fabsf(phase - 0.3f) < 0.0001f);
    player.doorDirection = 1;
    assert(BanjoHostInteraction(&player, &phase) == BANJO_ACTION_DOOR_RIGHT);

    player.actionFunc = item;
    assert(BanjoHostInteraction(&player, &phase) == BANJO_ACTION_WAIT);
    player.av2.actionVar2 = 2;
    player.skelAnime.curFrame = 10.5f;
    assert(BanjoHostInteraction(&player, &phase) == BANJO_ACTION_PRESENT_ITEM && phase == 0.5f);
    player.skelAnime.curFrame = 30.0f;
    assert(BanjoHostInteraction(&player, &phase) == BANJO_ACTION_PRESENT_ITEM && phase == 1.0f);

    player.csAction = 1;
    assert(BanjoHostInteraction(&player, &phase) == BANJO_ACTION_NONE);
    player.csAction = 0;
    player.stateFlags1 |= PLAYER_STATE1_DEAD;
    assert(BanjoHostInteraction(&player, &phase) == BANJO_ACTION_NONE);
    puts("PASS Banjo dialogue, both knob-door directions and held receipt poses with cutscene guards");
}

int main(void) {
    CheckInteractionPoses();
    HOST_LIST_FIRST(sPlay.actorCtx.actorLists[ACTORCAT_PLAYER]) = &sPlayer.actor;
    sPlayer.actor.update = FixtureActorUpdate;
    sPlayer.actor.gravity = -1.2f;
#ifdef MM_BUILD_DLL
    sPlayer.transformation = PLAYER_FORM_HUMAN;
    sPlayer.unk_B50 = 12.0f;
#else
    sPlayer.unk_880 = 12.0f;
#endif
    CollisionCheck_InitContext(&sPlay, &sPlay.colChkCtx);
#ifdef MM_BUILD_DLL
    IdleOnGround();
    gSaveContext.minigameStatus = MINIGAME_STATUS_ACTIVE;
    const Input minigame = Step(BTN_A | BTN_B);
    assert((minigame.press.button & (BTN_A | BTN_B)) == (BTN_A | BTN_B));
    assert(sPlayer.actionFunc == Player_Action_Idle && sCues[BANJO_SFX_JUMP] == 0 && sCues[BANJO_SFX_ROLL] == 0);
    gSaveContext.minigameStatus = MINIGAME_STATUS_INACTIVE;
    assert(Player_BanjoHasGameplayInput(&sPlay, &sPlayer));
    // Interface_Init installs END on ordinary scene entry, including Termina Field.
    gSaveContext.minigameStatus = MINIGAME_STATUS_END;
    Step(0);
#endif
    CheckGroundActions();
    CheckRollClock();
    CheckRollExit();
    CheckNativeLandingRoll();
    CheckTalonTrot();
    CheckFlapAndGlide();
    CheckFlightAndDart();
    CheckGroundPound();
    CheckCrouchAndEggs();
    CheckInterruptedActions();
    CheckNativeCarry();
    CheckJumpArcs();
    CheckWingMoveHeights();
#ifndef MM_BUILD_DLL
    CheckAssignableEquipment();
#endif
    CollisionCheck_DestroyContext(&sPlay, &sPlay.colChkCtx);
#ifdef COMBO_BUILD
    const char* build = "Combo";
#else
    const char* build = "standalone";
#endif
    printf("PASS Banjo %s %s host movement, Talon Trot, jump, roll, flap, glide, flight, climb, dart, "
           "pound, crouch, eggs, carry, and interruption\n", HOST_NAME, build);
    return 0;
}
