#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "BanjoMask.h"
#include "BanjoSfx.h"

typedef uint32_t u32;
typedef int32_t s32;
typedef int16_t s16;

enum {
    BTN_A = 1 << 0, BTN_B = 1 << 1, BTN_R = 1 << 2, BTN_L = 1 << 3,
    BTN_CUP = 1 << 4, BTN_CLEFT = 1 << 5, BTN_CDOWN = 1 << 6, BTN_CRIGHT = 1 << 7,
    BTN_DUP = 1 << 8, BTN_DLEFT = 1 << 9, BTN_DDOWN = 1 << 10, BTN_DRIGHT = 1 << 11, BTN_Z = 1 << 12,
    BGCHECKFLAG_GROUND = 1, BGCHECKFLAG_WALL = 2, BGCHECKFLAG_CEILING = 4, ACTOR_FLAG_TALK = 1, IN_WATER = 1,
    TRANS_TRIGGER_OFF = 0, TRANS_MODE_OFF = 0, TEXT_STATE_NONE = 0,
};

#define R_UPDATE_RATE 3
#define GET_PLAYER(play) ((play)->player)
#define CHECK_BTN_ALL(value, mask) (((value) & (mask)) == (mask))
#define CHECK_BTN_ANY(value, mask) (((value) & (mask)) != 0)
#define CLAMP(value, lo, hi) ((value) < (lo) ? (lo) : (value) > (hi) ? (hi) : (value))
#define Message_GetState(context) (*(context))

typedef struct {
    u32 button;
    int stick_x;
    int stick_y;
} Pad;

typedef struct {
    Pad cur;
    Pad prev;
    Pad press;
    Pad rel;
} Input;

typedef struct Player Player;
typedef struct PlayState PlayState;
typedef void (*Action)(Player*, PlayState*);

struct Player {
    struct {
        u32 bgCheckFlags;
        u32 flags;
        float gravity;
        struct { float y; } velocity;
        struct { struct { float y; } pos; } world;
        struct { struct { s16 y; } rot; } shape;
    } actor;
    struct {
        float curFrame;
    } skelAnime;
    Action actionFunc;
    u32 stateFlags1;
    bool bonked;
    bool ready;
    bool contextBlocksInput;
    bool interactionOffered;
    int textboxBtnCooldownTimer;
    float speed;
    s16 yaw;
    s16 fallStartHeight;
    s32 fallDistance;
};

struct PlayState {
    Player* player;
    u32 gameplayFrames;
    s32 scene;
    s32 msgCtx;
    s32 transitionTrigger;
    s32 transitionMode;
    bool scripted;
    struct {
        struct {
            s32 num;
        } curRoom;
    } roomCtx;
    struct {
        Input input[1];
    } state;
};

static int sRolls;
static int sEggs[2];
static int sTakeoffs;
static int sDartHits;
static int sPoundHits;
static bool sEggSpawnBlocked;

static int sSounds[BANJO_SFX_COUNT];
static int sSoundEvents;

void BanjoSfx_Play(BanjoSfxCue cue) {
    assert((unsigned)cue < BANJO_SFX_COUNT);
    sSounds[cue]++;
    sSoundEvents++;
}

static void Roll(Player* player, PlayState* play) {
    (void)player;
    (void)play;
}

static void Move(Player* player, PlayState* play) {
    (void)player;
    (void)play;
}

static void Airborne(Player* player, PlayState* play) {
    (void)player;
    (void)play;
}

bool BanjoMask_CanControl(const PlayState* play, const Player* player) {
    return player == GET_PLAYER(play) && player->ready;
}

bool BanjoMask_LaunchEgg(PlayState* play, Player* player, BanjoEggDirection direction) {
    assert(player == GET_PLAYER(play));
    assert(direction == BANJO_EGG_REAR || direction == BANJO_EGG_FORWARD);
    if (sEggSpawnBlocked) {
        return false;
    }
    sEggs[direction]++;
    return true;
}

static void StartRoll(PlayState* play, Player* player) {
    assert(player == GET_PLAYER(play));
    player->actionFunc = Roll;
    sRolls++;
}

static bool Play_InCsMode(PlayState* play) {
    return play->scripted;
}

static bool Player_BanjoHasGameplayInput(PlayState* play, Player* player) {
    (void)play;
    return !player->contextBlocksInput;
}

static bool Player_BanjoIsLocomotion(const Player* player) {
    return player->actionFunc == Move;
}

static bool Player_BanjoIsAerial(const Player* player) {
    return player->actionFunc == Airborne;
}

static bool Player_BanjoCanTakeOff(const PlayState* play, const Player* player) {
    return player == GET_PLAYER(play) && !player->interactionOffered;
}

static bool Player_BanjoTakeOff(PlayState* play, Player* player) {
    if (!Player_BanjoCanTakeOff(play, player)) {
        return false;
    }
    player->actionFunc = Airborne;
    player->actor.bgCheckFlags &= ~BGCHECKFLAG_GROUND;
    player->actor.velocity.y = 7.5f;
    sTakeoffs++;
    return true;
}

static bool Player_BanjoCanRoll(void) {
    return true;
}

static void Player_BanjoAirHit(PlayState* play, Player* player, bool groundPound) {
    assert(player == GET_PLAYER(play));
    if (groundPound) {
        assert(player->actor.bgCheckFlags & BGCHECKFLAG_GROUND);
        assert(player->fallDistance == 0);
        sPoundHits++;
    } else {
        assert(!(player->actor.bgCheckFlags & BGCHECKFLAG_GROUND));
        sDartHits++;
    }
}

static void Math_ScaledStepToS(s16* current, s16 target, s16 step) {
    const s16 delta = target - *current;
    *current += CLAMP(delta, -step, step);
}

#define BANJO_PLAYER_SCENE(play) ((play)->scene)
#define BANJO_PLAYER_IN_WATER IN_WATER
#define BANJO_PLAYER_ROLL Roll
#define BANJO_PLAYER_BONKED(player) ((player)->bonked)
#define BANJO_PLAYER_START_ROLL(play, player) StartRoll(play, player)
#define BANJO_PLAYER_STOP(player) ((player)->speed = 0.0f)
#define BANJO_PLAYER_SET_SPEED(player, value) ((player)->speed = (value))
#define BANJO_PLAYER_LOCK_AIR_YAW(player) ((void)(player))
#include "BanjoPlayer.inc"

static Input Update(PlayState* play, u32 held, u32 pressed) {
    Input* pad = &play->state.input[0];
    *pad = (Input){ .cur.button = held, .prev.button = pad->cur.button, .press.button = pressed,
                    .rel = { BTN_B | BTN_R, 30, 40 } };
    play->gameplayFrames++;
    Player_BanjoBeginInput(play, play->player);
    Input input = *pad;
    Player_BanjoFilterTargetInput(play, play->player, &input);
    Player_BanjoFilterMovementInput(play, play->player, &input, play->player->interactionOffered);
    const BanjoCommand command = Player_BanjoUpdateControls(play, play->player, &input, play->player->interactionOffered);
    if (!Player_BanjoRunCommand(play, play->player, command)) {
        play->player->actionFunc(play->player, play);
    }
    Player_BanjoDriveMotion(play, play->player, 0x4000, 30.0f);
    Player_BanjoEndInput(play, play->player);
    return input;
}

static void CheckHud(PlayState* play, BanjoHudLabel a, BanjoHudLabel b, bool forwardEgg) {
    const BanjoHudActions hud = BanjoMask_GetHudActions(play, play->player);
    assert(hud.active && hud.a == a && hud.b == b && hud.forwardEgg == forwardEgg);
}

static void CheckNativePadOwnership(void) {
    Player player = { .actor.bgCheckFlags = BGCHECKFLAG_GROUND, .actionFunc = Move, .ready = true };
    PlayState play = { .player = &player };
    Input* raw = &play.state.input[0];
    const u32 jump = BTN_A | BTN_CLEFT | BTN_DUP;
    raw->cur.button = jump;
    raw->press.button = BTN_CLEFT | BTN_DUP;
    Player_BanjoBeginInput(&play, &player);
    assert(raw->cur.button == BTN_A && raw->press.button == 0);
    Input filtered = *raw;
    filtered.press.button = 0;
    BanjoCommand command = Player_BanjoUpdateControls(&play, &player, &filtered, false);
    assert(command == BANJO_COMMAND_JUMP && Player_BanjoRunCommand(&play, &player, command));
    assert(player.actor.velocity.y == 7.5f && filtered.cur.button == 0);
    Player_BanjoEndInput(&play, &player);
    assert(raw->cur.button == jump && raw->press.button == (BTN_CLEFT | BTN_DUP));

    player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    player.actionFunc = Move;
    play.gameplayFrames++;
    raw->cur.button = BTN_B | BTN_CDOWN;
    raw->press.button = BTN_CDOWN;
    raw->rel.button = BTN_R;
    Player_BanjoBeginInput(&play, &player);
    assert(raw->cur.button == 0 && raw->press.button == 0 && raw->rel.button == 0);
    filtered = *raw;
    command = Player_BanjoUpdateControls(&play, &player, &filtered, false);
    assert(command == BANJO_COMMAND_ROLL && Player_BanjoRunCommand(&play, &player, command));
    Player_BanjoEndInput(&play, &player);
    assert(raw->cur.button == (BTN_B | BTN_CDOWN) && raw->press.button == BTN_CDOWN);
    assert(raw->rel.button == BTN_R);

    player.actionFunc = Move;
    player.textboxBtnCooldownTimer = 1;
    raw->cur.button = raw->press.button = BTN_B;
    Player_BanjoBeginInput(&play, &player);
    filtered = *raw;
    assert(Player_BanjoUpdateControls(&play, &player, &filtered, false) == BANJO_COMMAND_NONE);
    Player_BanjoEndInput(&play, &player);
    assert(raw->cur.button == BTN_B && raw->press.button == BTN_B);

    player.textboxBtnCooldownTimer = 0;
    play.gameplayFrames++;
    raw->cur.button = raw->press.button = 0;
    Player_BanjoBeginInput(&play, &player);
    filtered = (Input){ .cur.button = BTN_B, .press.button = BTN_B };
    assert(Player_BanjoUpdateControls(&play, &player, &filtered, false) == BANJO_COMMAND_NONE);
    assert(filtered.cur.button == 0 && filtered.press.button == 0);
    Player_BanjoEndInput(&play, &player);
}

static void CheckAerialControls(PlayState* play, Player* player) {
    player->ready = true;
    player->interactionOffered = true;
    assert(Update(play, BTN_A | BTN_L, BTN_A).press.button == BTN_A && sTakeoffs == 0);
    CheckHud(play, BANJO_HUD_NONE, BANJO_HUD_ROLL, false);
    player->interactionOffered = false;
    assert(Update(play, BTN_A, BTN_A).press.button == 0 && sTakeoffs == 1);
    assert(player->actionFunc == Airborne && player->actor.velocity.y == 7.5f);
    assert(sSounds[BANJO_SFX_JUMP] == 1);

    Update(play, 0, 0);
    CheckHud(play, BANJO_HUD_FLAP, BANJO_HUD_NONE, false);
    player->actor.velocity.y = -4.0f;
    assert(Update(play, BTN_A, BTN_A).press.button == 0);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_FLAP && player->actor.velocity.y == 4.0f);
    assert(sSounds[BANJO_SFX_KAZOOIE_OUT] == 1 && sSounds[BANJO_SFX_FLAP] == 0);
    CheckHud(play, BANJO_HUD_GLIDE, BANJO_HUD_NONE, false);
    player->actor.velocity.y = -6.0f;
    Update(play, BTN_A, 0);
    assert(fabsf(player->actor.velocity.y + player->actor.gravity + 1.8f) < 0.001f);
    for (int frame = 0; frame < 14; ++frame) {
        Update(play, 0, 0);
        assert(sSounds[BANJO_SFX_FLAP] == 1);
        assert(sSounds[BANJO_SFX_FLAP_EFFORT] == (frame >= 5));
    }
    assert(Update(play, BTN_A, BTN_A).press.button == 0);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_NONE);
    CheckHud(play, BANJO_HUD_NONE, BANJO_HUD_NONE, false);

    Update(play, BTN_L, 0);
    CheckHud(play, BANJO_HUD_FLY, BANJO_HUD_NONE, false);
    assert(Update(play, BTN_L | BTN_A, BTN_A).cur.button == 0);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_FLIGHT);
    assert(player->yaw > 0 && player->speed == 6.0f && player->actor.gravity == -1.2f);
    CheckHud(play, BANJO_HUD_CLIMB, BANJO_HUD_DART, false);
    assert(sSounds[BANJO_SFX_KAZOOIE_OUT] == 2 && sSounds[BANJO_SFX_FLIGHT_LIFTOFF] == 1);
    assert(sSounds[BANJO_SFX_FLIGHT_WING] == 1);
    for (int frame = 1; frame <= 11; ++frame) {
        Update(play, BTN_L, 0);
        assert(sSounds[BANJO_SFX_FLIGHT_WING] == (frame == 11 ? 2 : 1));
    }
    const s16 heading = player->yaw;
    Update(play, BTN_L | BTN_B, BTN_B);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_DART);
    assert(player->yaw == heading && player->speed == 16.0f && sDartHits == 1);
    assert(sSounds[BANJO_SFX_DART] == 1);
    CheckHud(play, BANJO_HUD_NONE, BANJO_HUD_NONE, false);
    Update(play, BTN_L | BTN_B, BTN_B);
    assert(sSounds[BANJO_SFX_DART] == 1 && sDartHits == 2);
    player->actor.bgCheckFlags = BGCHECKFLAG_WALL;
    Update(play, BTN_L, 0);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_FLIGHT && sDartHits == 2);
    CheckHud(play, BANJO_HUD_CLIMB, BANJO_HUD_NONE, false);
    player->actor.bgCheckFlags = BGCHECKFLAG_CEILING;
    Update(play, BTN_L | BTN_A, 0);
    assert(player->actor.velocity.y + player->actor.gravity < 0.0f);
    CheckHud(play, BANJO_HUD_NONE, BANJO_HUD_DART, false);
    player->actor.bgCheckFlags = 0;
    Update(play, BTN_L | BTN_B, BTN_B);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_DART && sDartHits == 3);
    assert(sSounds[BANJO_SFX_DART] == 2);
    Update(play, 0, 0);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_NONE && player->speed == 6.0f);

    Update(play, BTN_R, BTN_R);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_POUND && player->speed == 0.0f);
    assert(sSounds[BANJO_SFX_KAZOOIE_OUT] == 3 && sSounds[BANJO_SFX_POUND_IMPACT] == 0);
    Update(play, 0, 0);
    assert(sSounds[BANJO_SFX_POUND_FALL] == 0);
    Update(play, 0, 0);
    assert(sSounds[BANJO_SFX_POUND_FALL] == 1);
    assert(fabsf(player->actor.velocity.y + player->actor.gravity + 17.0f) < 0.001f);
    assert(sPoundHits == 0);
    player->actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    player->fallDistance = 900;
    Update(play, 0, 0);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_POUND_LAND && sPoundHits == 1);
    assert(sSounds[BANJO_SFX_POUND_IMPACT] == 1);
    assert(sSounds[BANJO_SFX_POUND_FALL] == 1);
    player->actionFunc = Move;
    for (int frame = 0; frame < 6; ++frame) {
        Update(play, 0, 0);
    }
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_NONE && sPoundHits == 1);

    Update(play, BTN_L | BTN_A, BTN_A);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_FLIGHT && sTakeoffs == 2);
    player->actor.velocity.y += player->actor.gravity;
    Update(play, BTN_L, 0);
    assert(player->actor.velocity.y + player->actor.gravity > 4.0f);
    play->roomCtx.curRoom.num++;
    Update(play, BTN_L, 0);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_NONE);
    Update(play, BTN_A, BTN_A);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_FLAP);
    player->stateFlags1 |= IN_WATER;
    Update(play, BTN_R, BTN_R);
    assert(BanjoMask_GetActionPose(play, player, NULL) == BANJO_ACTION_NONE && sPoundHits == 1);
}

static void CheckHeldGlideAndFlightChord(void) {
    Player player = {
        .actor.bgCheckFlags = BGCHECKFLAG_GROUND, .actor.gravity = -1.2f, .actionFunc = Move, .ready = true,
    };
    PlayState play = { .player = &player, .gameplayFrames = 100 };
    const int takeoffs = sTakeoffs;

    Update(&play, BTN_A, BTN_A);
    assert(sTakeoffs == takeoffs + 1 && player.actionFunc == Airborne);
    Update(&play, BTN_A, 0);
    assert(BanjoMask_GetActionPose(&play, &player, NULL) == BANJO_ACTION_NONE);
    player.actor.velocity.y = -0.5f;
    Update(&play, BTN_A, 0);
    assert(BanjoMask_GetActionPose(&play, &player, NULL) == BANJO_ACTION_FLAP);
    player.actor.velocity.y = -6.0f;
    Update(&play, BTN_A, 0);
    assert(fabsf(player.actor.velocity.y + player.actor.gravity + 1.8f) < 0.001f);

    Input* raw = &play.state.input[0];
    raw->cur.button = BTN_A | BTN_L;
    raw->press.button = BTN_L;
    Player_BanjoBeginInput(&play, &player);
    // A native input filter has already processed L for its own features.
    Input filtered = { .cur.button = BTN_A };
    play.gameplayFrames++;
    assert(Player_BanjoUpdateControls(&play, &player, &filtered, false) == BANJO_COMMAND_NONE);
    Player_BanjoDriveMotion(&play, &player, 0, 0.0f);
    assert(BanjoMask_GetActionPose(&play, &player, NULL) == BANJO_ACTION_FLIGHT);
    Player_BanjoEndInput(&play, &player);
    assert(raw->cur.button == (BTN_A | BTN_L) && raw->press.button == BTN_L);

    Update(&play, 0, 0);
    assert(BanjoMask_GetActionPose(&play, &player, NULL) == BANJO_ACTION_NONE);
    player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    player.actionFunc = Move;
    const int rolls = sRolls;
    Update(&play, BTN_B, BTN_B);
    assert(sRolls == rolls + 1 && player.actionFunc == Roll);
    assert(BanjoMask_GetActionPose(&play, &player, NULL) == BANJO_ACTION_ROLL);
}

static void CheckForwardShotRelease(void) {
    Player player = { .actor.bgCheckFlags = BGCHECKFLAG_GROUND, .actionFunc = Move, .ready = true };
    PlayState play = { .player = &player, .gameplayFrames = 150 };
    const int forwardEggs = sEggs[BANJO_EGG_FORWARD];
    Update(&play, BTN_R | BTN_CUP, BTN_CUP);
    assert(BanjoMask_GetActionPose(&play, &player, NULL) == BANJO_ACTION_EGG_FORWARD);
    assert(Update(&play, BTN_A, BTN_A).press.button == 0);
    for (int i = 0; i < 9; ++i) {
        Update(&play, 0, 0);
    }
    assert(sEggs[BANJO_EGG_FORWARD] == forwardEggs + 1);

    Update(&play, BTN_R | BTN_CUP, BTN_CUP);
    player.interactionOffered = true;
    assert(Update(&play, BTN_A, BTN_A).press.button == BTN_A);
    for (int i = 0; i < 10; ++i) {
        Update(&play, 0, 0);
    }
    assert(sEggs[BANJO_EGG_FORWARD] == forwardEggs + 1);
}

int main(void) {
    Player player = {
        .actor.bgCheckFlags = BGCHECKFLAG_GROUND, .actor.gravity = -1.2f, .actionFunc = Move, .speed = 6.0f,
    };
    PlayState play = { .player = &player };
    assert(Update(&play, BTN_B, BTN_B).press.button == BTN_B && sRolls == 0);
    assert(!BanjoMask_GetHudActions(&play, &player).active);

    player.ready = true;
    play.state.input[0].press.button = BTN_B;
    assert(Player_BanjoUpdateControls(&play, &player, &play.state.input[0], false) == BANJO_COMMAND_NONE);
    assert(play.state.input[0].press.button == BTN_B);
    play.msgCtx = 1;
    assert(Update(&play, BTN_B, BTN_B).press.button == BTN_B && sRolls == 0);
    assert(!BanjoMask_GetHudActions(&play, &player).active);
    play.msgCtx = TEXT_STATE_NONE;
    player.contextBlocksInput = true;
    assert(Update(&play, BTN_B, BTN_B).press.button == BTN_B && sRolls == 0);
    player.contextBlocksInput = false;

    player.speed = BANJO_TALON_RUN_SPEED - 0.1f;
    const Input shoulderInput = Update(&play, BTN_L | BTN_Z, BTN_L | BTN_Z);
    assert(shoulderInput.cur.button == 0 && shoulderInput.press.button == 0);
    assert(play.state.input[0].cur.button == (BTN_L | BTN_Z));
    play.state.input[0].cur.button = 0; // MM clears its pad before drawing.
    assert(BanjoMask_OwnsCameraShoulder(&play, &player) && BanjoMask_IsTalonTrotting(&play, &player));
    assert(BanjoMask_UsesStrideSfx(&play, &player));
    player.speed = BANJO_TALON_RUN_SPEED;
    Update(&play, BTN_L, 0);
    assert(BanjoMask_UsesStrideSfx(&play, &player));
    assert(sSounds[BANJO_SFX_STEP] == 0 && sSounds[BANJO_SFX_TROT_STEP] == 0);

    assert(Update(&play, BTN_Z, BTN_Z).press.button == BTN_Z);
    assert(!BanjoMask_OwnsCameraShoulder(&play, &player) && !BanjoMask_IsTalonTrotting(&play, &player));
    CheckHud(&play, BANJO_HUD_JUMP, BANJO_HUD_ROLL, false);
    const Input itemInput = Update(&play, BTN_CLEFT | BTN_DUP, BTN_CLEFT | BTN_DUP);
    assert(itemInput.cur.button == 0 && itemInput.press.button == 0);
    play.gameplayFrames++;
    assert(!BanjoMask_GetHudActions(&play, &player).active);
    const Input rollInput = Update(&play, BTN_L | BTN_B, BTN_B);
    assert(rollInput.cur.button == 0 && rollInput.press.button == 0 && rollInput.rel.button == 0);
    assert(sRolls == 1 && player.actionFunc == Roll && sSounds[BANJO_SFX_ROLL] == 1);
    float phase = -1.0f;
    player.skelAnime.curFrame = 10.0f;
    assert(BanjoMask_GetActionPose(&play, &player, &phase) == BANJO_ACTION_ROLL && phase == 0.5f);
    player.contextBlocksInput = true;
    Update(&play, 0, 0);
    assert(BanjoMask_GetActionPose(&play, &player, &phase) == BANJO_ACTION_ROLL && phase == 0.5f);
    player.contextBlocksInput = false;
    Update(&play, BTN_B, BTN_B);
    assert(sRolls == 1);
    player.bonked = true;
    assert(BanjoMask_GetActionPose(&play, &player, &phase) == BANJO_ACTION_NONE && phase == 0.0f);
    player.bonked = false;
    player.actionFunc = Move;

    const int soundsBeforeCrouch = sSoundEvents;
    const Input crouchInput = Update(&play, BTN_R, BTN_R);
    assert(crouchInput.cur.button == 0 && crouchInput.rel.stick_x == 0 && crouchInput.rel.stick_y == 0);
    assert(player.speed == 0.0f && BanjoMask_GetActionPose(&play, &player, &phase) == BANJO_ACTION_CROUCH);
    assert(phase > 0.0f && phase < 1.0f);
    assert(sSoundEvents == soundsBeforeCrouch);
    assert(!BanjoMask_UsesStrideSfx(&play, &player));
    CheckHud(&play, BANJO_HUD_NONE, BANJO_HUD_TOSS_EGG, true);
    assert(Update(&play, BTN_R | BTN_A, BTN_A).press.button == 0);
    assert(player.actionFunc == Move && BanjoMask_GetActionPose(&play, &player, NULL) == BANJO_ACTION_CROUCH);
    Update(&play, BTN_R | BTN_B, BTN_B);
    assert(BanjoMask_GetActionPose(&play, &player, &phase) == BANJO_ACTION_EGG && phase == 0.0f);
    CheckHud(&play, BANJO_HUD_NONE, BANJO_HUD_NONE, false);
    for (int update = 1; update <= 10; ++update) {
        // A held or repeated B during the windup cannot re-arm the current egg.
        Update(&play, BTN_R | BTN_B, update == 2 ? BTN_B : 0);
        assert(sEggs[BANJO_EGG_REAR] == (update >= 5));
        assert(sSounds[BANJO_SFX_REAR_EGG] == (update >= 5));
    }
    assert(sSoundEvents == soundsBeforeCrouch + 1);
    assert(BanjoMask_GetActionPose(&play, &player, &phase) == BANJO_ACTION_CROUCH && phase == 1.0f);
    CheckHud(&play, BANJO_HUD_NONE, BANJO_HUD_TOSS_EGG, true);

    Update(&play, BTN_R | BTN_B, BTN_B);
    Update(&play, BTN_R, 0);
    play.roomCtx.curRoom.num++;
    for (int frames = 0; frames < 10; ++frames) {
        Update(&play, BTN_R, 0);
    }
    assert(sEggs[BANJO_EGG_REAR] == 1);

    Update(&play, BTN_R | BTN_B, BTN_B);
    player.actor.bgCheckFlags = 0;
    assert(Update(&play, BTN_R | BTN_B, BTN_B).press.button == 0);
    player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    for (int frames = 0; frames < 10; ++frames) {
        Update(&play, BTN_R, 0);
    }
    assert(sEggs[BANJO_EGG_REAR] == 1 && sRolls == 1);

    assert(Update(&play, BTN_CUP, BTN_CUP).press.button == 0);
    assert(Update(&play, BTN_R | BTN_CUP, BTN_CUP).press.button == 0);
    assert(BanjoMask_GetActionPose(&play, &player, &phase) == BANJO_ACTION_EGG_FORWARD && phase == 0.0f);
    for (int frame = 1; frame <= 10; ++frame) {
        Update(&play, BTN_R, 0);
        assert(sEggs[BANJO_EGG_FORWARD] == (frame >= 5));
        assert(sSounds[BANJO_SFX_FORWARD_WINDUP] == 1);
        assert(sSounds[BANJO_SFX_FORWARD_EGG] == (frame >= 5));
    }
    assert(sEggs[BANJO_EGG_REAR] == 1 && sSounds[BANJO_SFX_REAR_EGG] == 1);

    sEggSpawnBlocked = true;
    Update(&play, BTN_R | BTN_CUP, BTN_CUP);
    for (int frame = 1; frame <= 10; ++frame) {
        Update(&play, BTN_R, 0);
    }
    assert(sEggs[BANJO_EGG_FORWARD] == 1 && sSounds[BANJO_SFX_FORWARD_EGG] == 1);
    sEggSpawnBlocked = false;

    player.interactionOffered = true;
    const Input contextInput = Update(&play, BTN_A | BTN_R | BTN_B, BTN_A | BTN_R | BTN_B);
    assert(contextInput.press.button == BTN_A && contextInput.rel.stick_x == 30);
    assert(BanjoMask_GetActionPose(&play, &player, NULL) == BANJO_ACTION_NONE);
    player.interactionOffered = false;
    player.ready = false;
    assert(Update(&play, BTN_B | BTN_R, BTN_B).press.button == BTN_B && sRolls == 1);

    CheckAerialControls(&play, &player);
    CheckNativePadOwnership();
    CheckHeldGlideAndFlightChord();
    CheckForwardShotRelease();
    puts("PASS Banjo player controls, action sound timing, native input handoff, both egg shots, flight, and ground impact");
    return 0;
}
