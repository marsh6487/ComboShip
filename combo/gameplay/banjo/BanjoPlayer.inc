#include "BanjoActions.h"
#include "BanjoSfx.h"

#include <libultraship/log/luslog.h>

typedef struct {
    const PlayState* play;
    const Player* player;
    s32 scene;
    s32 room;
    u32 frame;
    bool controls;
    bool holdL;
    bool trotChord;
    bool talonTrot;
    bool jumpHeld;
    bool flightStarted;
    bool forwardWindup;
    bool flapStarted;
    bool flapLift;
    bool flipStarted;
    bool flipSwipe;
    bool flapEffort;
    bool wingBeat;
    bool dartStarted;
    bool poundStarted;
    bool poundDescent;
    bool rolling;
    bool takeoffOffered;
    bool actionButtonsEnabled;
    s16 airYaw;
    float flightPitch;
    float flightRoll;
    float flightStickX;
    float flightStickY;
    bool flightSharpTurn;
    float rollSpeed;
    BanjoActionState action;
} BanjoPlayerControls;

static BanjoPlayerControls sBanjoControls;

enum {
    BANJO_EQUIPMENT_BUTTONS = BTN_B | BTN_L | BTN_R | BTN_CUP | BTN_CLEFT | BTN_CDOWN | BTN_CRIGHT | BTN_DUP |
                              BTN_DLEFT | BTN_DDOWN | BTN_DRIGHT,
    BANJO_ACTION_BUTTONS = BTN_A | BTN_B | BTN_L | BTN_R | BTN_CUP | BTN_CLEFT,
};

static struct {
    const PlayState* play;
    const Player* player;
    u32 held;
    u32 pressed;
    u32 released;
    u32 actionPress;
    u32 actionMask;
    u32 tracePress;
    bool traceEnabled;
    bool dispatched;
} sBanjoPad;

static const char* Player_BanjoInputBlock(PlayState* play, Player* player) {
    if (play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF) {
        return "transition";
    }
    if (Play_InCsMode(play)) {
        return "cutscene";
    }
    if ((player->actor.flags & ACTOR_FLAG_TALK) || Message_GetState(&play->msgCtx) != TEXT_STATE_NONE) {
        return "message";
    }
    return Player_BanjoHasGameplayInput(play, player) ? NULL : "host-input";
}

static void Player_BanjoTraceInputBlock(const PlayState* play, const Player* player, u32 press, const char* reason) {
    if (press != 0) {
        LUSLOG_INFO("[BanjoAction] %s scene=%d room=%d frame=%u A=%d B=%d blocked=%s flags1=0x%08X flags3=0x%08X "
                    "pressed=0x%X",
                    BANJO_PLAYER_HOST, BANJO_PLAYER_SCENE(play), play->roomCtx.curRoom.num, play->gameplayFrames,
                    (press & BTN_A) != 0, (press & BTN_B) != 0, reason, player->stateFlags1, player->stateFlags3,
                    press);
    }
}

static void Player_BanjoClearButtons(Input* input, u32 mask) {
    input->cur.button &= ~mask;
    input->press.button &= ~mask;
    input->rel.button &= ~mask;
}

static void Player_BanjoBeginInput(PlayState* play, Player* player) {
    if (player != GET_PLAYER(play)) {
        return;
    }
    Input* pad = &play->state.input[0];
    const u32 edges = pad->press.button | (pad->cur.button & ~pad->prev.button);
    const bool traceEnabled = BanjoMask_IsActionTraceEnabled();
    const u32 tracePress = traceEnabled ? edges & BANJO_ACTION_BUTTONS : 0;
    const char* block = BanjoMask_CanControl(play, player) ? Player_BanjoInputBlock(play, player) : "banjo-unavailable";
    if (block != NULL) {
        Player_BanjoTraceInputBlock(play, player, tracePress, block);
        return;
    }

    // Some equipment hooks use the pad before Player_UpdateCommon copies it.
    // Reserve Banjo's buttons for this player update and restore them for the rest of the game.
    sBanjoPad.play = play;
    sBanjoPad.player = player;
    sBanjoPad.held = pad->cur.button;
    sBanjoPad.pressed = pad->press.button;
    sBanjoPad.released = pad->rel.button;
    sBanjoPad.actionMask = player->textboxBtnCooldownTimer == 0 ? BANJO_ACTION_BUTTONS : BTN_R | BTN_L;
    sBanjoPad.actionPress = edges & sBanjoPad.actionMask;
    sBanjoPad.tracePress = tracePress;
    sBanjoPad.traceEnabled = traceEnabled;
    sBanjoPad.dispatched = false;
    Player_BanjoClearButtons(pad, BANJO_EQUIPMENT_BUTTONS);
}

static bool Player_BanjoHasPad(const PlayState* play, const Player* player) {
    return sBanjoPad.play == play && sBanjoPad.player == player;
}

static bool Player_BanjoSameRoom(const PlayState* play, const Player* player) {
    return sBanjoControls.play == play && sBanjoControls.player == player &&
           sBanjoControls.scene == BANJO_PLAYER_SCENE(play) && sBanjoControls.room == play->roomCtx.curRoom.num;
}

static bool Player_BanjoOnLand(const Player* player) {
    return (player->actor.bgCheckFlags & BGCHECKFLAG_GROUND) && !(player->stateFlags1 & BANJO_PLAYER_IN_WATER);
}

static bool Player_BanjoControlsThisFrame(const PlayState* play, const Player* player) {
    return sBanjoControls.controls && Player_BanjoSameRoom(play, player) &&
           sBanjoControls.frame == play->gameplayFrames;
}

static bool Player_BanjoControlsLastFrame(const PlayState* play, const Player* player) {
    return sBanjoControls.controls && Player_BanjoSameRoom(play, player) &&
           play->gameplayFrames - sBanjoControls.frame == 1;
}

static bool Player_BanjoTrotChord(const PlayState* play, const Player* player) {
    if (!(sBanjoPad.held & BTN_R)) {
        return false;
    }
    if (Player_BanjoControlsLastFrame(play, player) && sBanjoControls.trotChord) {
        return true;
    }
    return (sBanjoPad.actionPress & BTN_CLEFT) && Player_BanjoOnLand(player) && Player_BanjoIsLocomotion(player) &&
           !(Player_BanjoControlsLastFrame(play, player) && BanjoActions_IsEgg(sBanjoControls.action.pose));
}

static bool Player_BanjoTrotHeld(bool chord, u32 held) {
    return chord || (held & (BTN_L | BTN_R)) == BTN_L;
}

static void Player_BanjoFilterTargetInput(const PlayState* play, const Player* player, Input* input) {
    if (Player_BanjoHasPad(play, player) && BanjoMask_OwnsCameraShoulder(play, player)) {
        // Flight uses Z for a sharper bank. A shared L/Z binding belongs to Banjo while L is held.
        Player_BanjoClearButtons(input, BTN_L | BTN_Z);
    }
}

static unsigned Player_BanjoTickUnits(void) {
    return R_UPDATE_RATE > 0 ? R_UPDATE_RATE : 1;
}

static void Player_BanjoMoveWithGravity(PlayState* play, Player* player, void (*integrate)(Actor*)) {
    const float hostGravity = player->actor.gravity;
    BanjoActionState* action = &sBanjoControls.action;
    // Both engines integrate velocity before dispatching this frame's player action.
    if (Player_BanjoHasPad(play, player) && Player_BanjoControlsLastFrame(play, player) && Player_BanjoIsAerial(player) &&
        !Player_BanjoOnLand(player) && !(player->stateFlags1 & BANJO_PLAYER_IN_WATER)) {
        float gravity = 0.0f;
        float terminal = 0.0f;
        if (action->pose == BANJO_ACTION_JUMP) {
            if (!(sBanjoPad.held & BTN_A) && player->actor.velocity.y > 0.0f) {
                action->jumpCut = true;
            }
            gravity = action->jumpCut ? -2700.0f : -1350.0f;
        } else if (BanjoActions_IsFlap(action->pose)) {
            gravity = action->wingsReleased ? -2700.0f : -1100.0f;
            terminal = action->pose == BANJO_ACTION_FLAP && !action->wingsReleased ? -399.9f : 0.0f;
        } else if (BanjoActions_IsFlip(action->pose)) {
            gravity = -1200.0f;
            terminal = action->pose != BANJO_ACTION_FLIP_EXIT ? -533.3f : 0.0f;
        } else if (action->pose == BANJO_ACTION_POUND_REBOUND) {
            gravity = BANJO_POUND_REBOUND_GRAVITY;
        } else if (action->pose == BANJO_ACTION_FLIGHT) {
            const float dive = fmaxf(0.0f, sBanjoControls.flightPitch) / BANJO_FLIGHT_DIVE_ANGLE;
            const float pitchUp = fmaxf(0.0f, -sBanjoControls.flightPitch) / BANJO_FLIGHT_CLIMB_ANGLE;
            gravity = action->flightLaunching ? -1200.0f : -300.0f - 400.0f * dive;
            if (!action->flightLaunching) {
                terminal = -99.9f - 900.0f * dive * dive - 260.0f * pitchUp * pitchUp;
            }
        }
        if (gravity != 0.0f || action->pose == BANJO_ACTION_DART) {
            player->actor.gravity = gravity * BANJO_ACTOR_SPEED / 60.0f * Player_BanjoTickUnits();
            if (terminal < 0.0f) {
                player->actor.velocity.y =
                    fmaxf(player->actor.velocity.y, terminal * BANJO_ACTOR_SPEED - player->actor.gravity);
            }
        }
    }
    RocBoots_MoveWithGravity(player, integrate);
    player->actor.gravity = hostGravity;
}

static bool Player_BanjoRollActive(const PlayState* play, const Player* player) {
    return Player_BanjoControlsThisFrame(play, player) && sBanjoControls.action.pose == BANJO_ACTION_ROLL;
}

static bool Player_BanjoRollAttacking(void) {
    return sBanjoControls.action.pose == BANJO_ACTION_ROLL &&
           BanjoActions_RollPhase(sBanjoControls.action.ticks) < BANJO_ROLL_RELEASE_PHASE;
}

static float Player_BanjoRollSpeed(void) {
    return sBanjoControls.rollSpeed;
}

static void Player_BanjoEndInput(PlayState* play, const Player* player) {
    if (!Player_BanjoHasPad(play, player)) {
        return;
    }
    if (!sBanjoPad.dispatched) {
        Player_BanjoTraceInputBlock(play, player, sBanjoPad.tracePress, "player-action-skipped");
    } else if (sBanjoPad.traceEnabled && Player_BanjoControlsThisFrame(play, player)) {
        float phase;
        const BanjoActionPose pose = BanjoMask_GetActionPose(play, player, &phase);
        LUSLOG_INFO("[BanjoAction] %s scene=%d room=%d frame=%u action=%d phase=%.3f ground=%d trot=%d "
                    "held=0x%X x=%.2f y=%.2f z=%.2f speed=%.2f velocityY=%.2f",
                    BANJO_PLAYER_HOST, BANJO_PLAYER_SCENE(play), play->roomCtx.curRoom.num, play->gameplayFrames, pose,
                    phase, Player_BanjoOnLand(player), BanjoMask_IsTalonTrotting(play, player), sBanjoPad.held,
                    player->actor.world.pos.x, player->actor.world.pos.y, player->actor.world.pos.z,
                    BANJO_PLAYER_SPEED(player), player->actor.velocity.y);
    }
    Input* pad = &play->state.input[0];
    Player_BanjoClearButtons(pad, BANJO_EQUIPMENT_BUTTONS);
    pad->cur.button |= sBanjoPad.held & BANJO_EQUIPMENT_BUTTONS;
    pad->press.button |= sBanjoPad.pressed & BANJO_EQUIPMENT_BUTTONS;
    pad->rel.button |= sBanjoPad.released & BANJO_EQUIPMENT_BUTTONS;
    sBanjoPad.play = NULL;
    sBanjoPad.player = NULL;
    sBanjoPad.tracePress = 0;
    sBanjoPad.traceEnabled = false;
}

bool BanjoMask_OwnsCameraShoulder(const PlayState* play, const Player* player) {
    if (player == NULL) {
        return false;
    }
    if (Player_BanjoControlsThisFrame(play, player)) {
        return sBanjoControls.holdL || BanjoActions_IsFlying(sBanjoControls.action.pose);
    }
    return Player_BanjoHasPad(play, player) &&
           ((sBanjoPad.held & BTN_L) ||
            (Player_BanjoControlsLastFrame(play, player) && BanjoActions_IsFlying(sBanjoControls.action.pose)));
}

bool BanjoMask_IsTalonTrotting(const PlayState* play, const Player* player) {
    if (player == NULL || !Player_BanjoOnLand(player) || !Player_BanjoIsLocomotion(player)) {
        return false;
    }
    if (Player_BanjoControlsThisFrame(play, player)) {
        return sBanjoControls.talonTrot && sBanjoControls.action.pose == BANJO_ACTION_NONE;
    }
    // Some native locomotion paths ask for speed before the action dispatch commits the frame.
    return Player_BanjoHasPad(play, player) && Player_BanjoTrotHeld(Player_BanjoTrotChord(play, player), sBanjoPad.held);
}

static void Player_BanjoFilterMovementInput(const PlayState* play, const Player* player, Input* input,
                                            bool contextAction) {
    if (Player_BanjoHasPad(play, player) && Player_BanjoOnLand(player) && Player_BanjoIsLocomotion(player) &&
        !(contextAction && (sBanjoPad.actionPress & BTN_A)) &&
        (((sBanjoPad.held & BTN_R) && !Player_BanjoTrotChord(play, player)) ||
         (Player_BanjoControlsLastFrame(play, player) && BanjoActions_IsEgg(sBanjoControls.action.pose)))) {
        input->rel.stick_x = 0;
        input->rel.stick_y = 0;
    }
}

bool BanjoMask_UsesStrideSfx(const PlayState* play, const Player* player) {
    return play != NULL && Player_BanjoControlsThisFrame(play, player) && Player_BanjoOnLand(player) &&
           Player_BanjoIsLocomotion(player) && sBanjoControls.action.pose == BANJO_ACTION_NONE;
}

BanjoHudActions BanjoMask_GetHudActions(const PlayState* play, const Player* player) {
    if (!Player_BanjoControlsThisFrame(play, player)) {
        return (BanjoHudActions){ 0 };
    }

    BanjoHudActions hud = { .active = true };
    if (!sBanjoControls.actionButtonsEnabled) {
        return hud;
    }
    const BanjoActionState* action = &sBanjoControls.action;
    if (Player_BanjoOnLand(player)) {
        const bool rolling = Player_BanjoIsCommandRoll(player) && Player_BanjoRollActive(play, player);
        if ((!rolling && !Player_BanjoIsLocomotion(player)) || BanjoActions_IsEgg(action->pose) ||
            BanjoActions_IsPoundGrounded(action->pose) || BanjoActions_IsFlip(action->pose)) {
            return hud;
        }
        if (action->pose == BANJO_ACTION_CROUCH) {
            if (sBanjoControls.takeoffOffered) {
                hud.a = BANJO_HUD_BACKFLIP;
            }
            hud.b = BANJO_HUD_TOSS_EGG;
            hud.forwardEgg = true;
            return hud;
        }
        if (sBanjoControls.takeoffOffered && Player_BanjoCanTakeOff(play, player)) {
            hud.a = sBanjoControls.holdL ? BANJO_HUD_FLY : BANJO_HUD_JUMP;
        }
        if (!rolling && Player_BanjoCanRoll()) {
            hud.b = BANJO_HUD_ROLL;
        }
    } else if (!(player->stateFlags1 & BANJO_PLAYER_IN_WATER) && Player_BanjoIsAerial(player)) {
        switch (action->pose) {
            case BANJO_ACTION_FLIGHT:
                if (BanjoActions_FlightBoostReady(action) && !(player->actor.bgCheckFlags & BGCHECKFLAG_CEILING)) {
                    hud.a = BANJO_HUD_CLIMB;
                }
                if (!action->flightLaunching && action->flightDartCooldown == 0 &&
                    !(player->actor.bgCheckFlags & (BGCHECKFLAG_WALL | BGCHECKFLAG_CEILING))) {
                    hud.b = BANJO_HUD_DART;
                }
                break;
            case BANJO_ACTION_FLAP_ENTER:
            case BANJO_ACTION_FLAP:
            case BANJO_ACTION_JUMP:
            case BANJO_ACTION_NONE:
                if (sBanjoControls.holdL) {
                    hud.a = BANJO_HUD_FLY;
                } else if (BanjoActions_IsFlap(action->pose)) {
                    hud.a = action->wingsReleased ? BANJO_HUD_NONE : BANJO_HUD_GLIDE;
                } else if (!action->flapUsed) {
                    hud.a = BANJO_HUD_FLAP;
                }
                break;
            default:
                break;
        }
    }
    return hud;
}

BanjoActionPose BanjoMask_GetActionPose(const PlayState* play, const Player* player, float* phase) {
    if (phase != NULL) {
        *phase = 0.0f;
    }
    if (player->stateFlags1 & BANJO_PLAYER_IN_WATER) {
        return BANJO_ACTION_NONE;
    }

    const bool controls = Player_BanjoControlsThisFrame(play, player);
    const bool ground = Player_BanjoOnLand(player);
    if (controls && Player_BanjoIsCommandRoll(player) && Player_BanjoRollActive(play, player)) {
        if (phase != NULL) {
            *phase = BanjoActions_RollPhase(sBanjoControls.action.ticks);
        }
        return BANJO_ACTION_ROLL;
    }
    const bool ongoingRoll = sBanjoControls.rolling && Player_BanjoSameRoom(play, player);
    if (player->actionFunc == BANJO_PLAYER_ROLL && (ongoingRoll || (controls && ground))) {
        if (BANJO_PLAYER_BONKED(player)) {
            return BANJO_ACTION_NONE;
        }
        if (phase != NULL) {
            *phase = CLAMP(player->skelAnime.curFrame / 20.0f, 0.0f, 1.0f);
        }
        return BANJO_ACTION_ROLL;
    }

    if (!controls) {
        return BANJO_ACTION_NONE;
    }
    const BanjoActionState* action = &sBanjoControls.action;
    if (action->pose == BANJO_ACTION_ROLL) {
        return BANJO_ACTION_NONE;
    }
    if (action->pose == BANJO_ACTION_JUMP) {
        if (action->jumpStage == BANJO_JUMP_LONG_FALL ||
            !(Player_BanjoIsAerial(player) ||
              (ground && (Player_BanjoIsLanding(player) || Player_BanjoIsLocomotion(player))))) {
            return BANJO_ACTION_NONE;
        }
    } else if (BanjoActions_IsFlip(action->pose)) {
        if (!(Player_BanjoIsAerial(player) ||
              (ground && (Player_BanjoIsLocomotion(player) || Player_BanjoIsLanding(player))))) {
            return BANJO_ACTION_NONE;
        }
    } else if (BanjoActions_IsAerial(action->pose)) {
        if (ground || !Player_BanjoIsAerial(player)) {
            return BANJO_ACTION_NONE;
        }
    } else if (!ground || (!BanjoActions_IsPoundGrounded(action->pose) && !Player_BanjoIsLocomotion(player))) {
        return BANJO_ACTION_NONE;
    }
    if (phase != NULL) {
        *phase = BanjoActions_Phase(action);
    }
    return action->pose;
}

bool BanjoMask_GetFlightAttitude(const PlayState* play, const Player* player, float* pitch, float* roll) {
    if (player == NULL || !BanjoActions_IsFlying(BanjoMask_GetActionPose(play, player, NULL))) {
        return false;
    }
    *pitch = sBanjoControls.flightPitch;
    *roll = sBanjoControls.flightRoll;
    return true;
}

static void Player_BanjoResetFall(Player* player);

static const char* Player_BanjoCommandName(BanjoCommand command) {
    switch (command) {
        case BANJO_COMMAND_JUMP:
            return "jump";
        case BANJO_COMMAND_FLIP:
            return "flap-flip";
        case BANJO_COMMAND_ROLL:
            return "roll";
        case BANJO_COMMAND_NONE:
            return "none";
        case BANJO_COMMAND_REAR_EGG:
            return "rear-egg";
        case BANJO_COMMAND_FORWARD_EGG:
            return "forward-egg";
        case BANJO_COMMAND_POUND_IMPACT:
            return "pound-impact";
        case BANJO_COMMAND_POUND_REBOUND:
            return "pound-rebound";
    }
    return "unknown";
}

static BanjoCommand Player_BanjoUpdateControls(PlayState* play, Player* player, Input* input, bool contextAction) {
    if (player != GET_PLAYER(play)) {
        return BANJO_COMMAND_NONE;
    }
    const u32 frame = play->gameplayFrames;
    const bool ground = Player_BanjoOnLand(player);
    const bool sameRoom = Player_BanjoSameRoom(play, player);
    const bool continuous = Player_BanjoControlsLastFrame(play, player);
    const bool rolling = sameRoom && sBanjoControls.rolling && player->actionFunc == BANJO_PLAYER_ROLL;
    const bool commandRoll =
        continuous && Player_BanjoIsCommandRoll(player) && sBanjoControls.action.pose == BANJO_ACTION_ROLL;
    const float rollSpeed = commandRoll ? sBanjoControls.rollSpeed : BANJO_PLAYER_SPEED(player);
    const bool jumpHeld = continuous && sBanjoControls.jumpHeld;
    const BanjoActionState previous = continuous ? sBanjoControls.action : (BanjoActionState){ 0 };
    BanjoActionState action = previous;
    const bool wasFlying = BanjoActions_IsFlying(action.pose);
    const bool trotChord = Player_BanjoHasPad(play, player) && Player_BanjoTrotChord(play, player);

    sBanjoControls = (BanjoPlayerControls){
        .play = play,
        .player = player,
        .scene = BANJO_PLAYER_SCENE(play),
        .room = play->roomCtx.curRoom.num,
        .frame = frame,
        .airYaw = wasFlying ? sBanjoControls.airYaw : player->actor.shape.rot.y,
        .flightPitch = wasFlying ? sBanjoControls.flightPitch : 0.0f,
        .flightRoll = wasFlying ? sBanjoControls.flightRoll : 0.0f,
        .action.flapUsed = action.flapUsed && !ground,
        .rolling = rolling,
    };

    if (!Player_BanjoHasPad(play, player)) {
        return BANJO_COMMAND_NONE;
    }
    sBanjoPad.dispatched = true;
    const char* block = input == &play->state.input[0] ? "raw-pad-alias" : Player_BanjoInputBlock(play, player);
    if (block != NULL) {
        Player_BanjoTraceInputBlock(play, player, sBanjoPad.tracePress, block);
        return BANJO_COMMAND_NONE;
    }

    // Use the same controller sample for held modifiers and action edges. Native
    // item hooks receive a filtered copy and can clear or remap its A/B state.
    const u32 press = sBanjoPad.actionPress;
    const u32 held = sBanjoPad.held & sBanjoPad.actionMask;
    const bool pressA = CHECK_BTN_ALL(press, BTN_A);
    const bool holdA = CHECK_BTN_ALL(held, BTN_A);
    const bool holdL = CHECK_BTN_ALL(held, BTN_L);
    const bool crouch = CHECK_BTN_ALL(held, BTN_R) && !trotChord;
    const bool canWalk = ground && Player_BanjoIsLocomotion(player);
    const bool canAir = !(player->stateFlags1 & BANJO_PLAYER_IN_WATER) && Player_BanjoIsAerial(player);
    const bool forwardEgg = canWalk && crouch && !pressA && CHECK_BTN_ALL(press, BTN_CUP);
    const bool eggInProgress = BanjoActions_IsEgg(action.pose);
    const bool interaction = (canWalk || (ground && commandRoll)) && contextAction;
    const bool freeToJump =
        (canWalk || (ground && commandRoll)) && !interaction && Player_BanjoCanTakeOff(play, player);
    const bool takeoffAllowed = freeToJump && (!crouch || canWalk);
    const bool takeoffOffered = takeoffAllowed && !eggInProgress;
    const bool takeoff = takeoffOffered && pressA;
    // A real interaction can interrupt a shot. Pressing A on open ground
    // during the windup must not discard the egg before the release frame.
    const bool contextPressed = interaction && pressA;
    const bool hoverFromJump =
        jumpHeld && holdA && player->actor.velocity.y <= 0.0f && !(player->actor.bgCheckFlags & BGCHECKFLAG_CEILING);
    const BanjoActionInput buttons = {
        .canAct = (ground ? canWalk : canAir) && !contextPressed,
        .canLand = canAir,
        .contextPressed = contextPressed,
        .crouchHeld = crouch,
        .flightModifier = holdL,
        .flightPressed = holdL && (pressA || (holdA && CHECK_BTN_ALL(press, BTN_L))),
        .flapPressed = pressA,
        .jumpPressed = ground ? takeoff : (pressA || hoverFromJump),
        .jumpHeld = holdA,
        .flipAllowed = freeToJump && canWalk,
        .attackPressed = CHECK_BTN_ALL(press, BTN_B),
        .poundPressed = CHECK_BTN_ALL(press, BTN_R),
        .forwardEggPressed = forwardEgg,
        .hitWall = (player->actor.bgCheckFlags & BGCHECKFLAG_WALL) != 0,
        .hitCeiling = (player->actor.bgCheckFlags & BGCHECKFLAG_CEILING) != 0,
    };
    const unsigned ticks = Player_BanjoTickUnits();
    BanjoCommand command = BANJO_COMMAND_NONE;
    if (ground && wasFlying) {
        Player_BanjoResetFall(player);
        BanjoActions_SetPose(&action, BANJO_ACTION_NONE);
    } else if (commandRoll && contextPressed) {
        Player_BanjoEndRoll(play, player);
        BanjoActions_SetPose(&action, BANJO_ACTION_NONE);
    } else if (commandRoll && ground) {
        if (takeoff) {
            BanjoActions_SetPose(&action, holdL ? BANJO_ACTION_FLIGHT : BANJO_ACTION_JUMP);
            command = BANJO_COMMAND_JUMP;
        } else {
            action.ticks = BanjoActions_Advance(action.ticks, ticks, BANJO_ROLL_MAX_TICKS);
            if (BanjoActions_RollPhase(action.ticks) >= 1.0f) {
                BanjoActions_SetPose(&action, BANJO_ACTION_NONE);
            }
        }
    } else if (ground && BanjoActions_IsFlip(action.pose) &&
               (action.pose != BANJO_ACTION_FLIP_ENTER || action.ticks >= BANJO_FLIP_LAUNCH_TICKS) && !contextPressed &&
               (canAir || canWalk || Player_BanjoIsLanding(player))) {
        if (!BanjoActions_IsFlipLanding(action.pose)) {
            BanjoActions_SetPose(&action, action.pose == BANJO_ACTION_FLIP_EXIT ? BANJO_ACTION_FLIP_LAND_TUCKED
                                                                                : BANJO_ACTION_FLIP_LAND);
        } else {
            action.ticks = BanjoActions_Advance(action.ticks, ticks, BANJO_FLIP_LAND_TICKS);
            if (action.ticks == BANJO_FLIP_LAND_TICKS) {
                BanjoActions_SetPose(&action, BANJO_ACTION_NONE);
            }
        }
    } else if (ground && previous.pose == BANJO_ACTION_JUMP && !contextPressed && !takeoff && !crouch &&
               !buttons.attackPressed &&
               (canAir || Player_BanjoIsLanding(player) ||
                (canWalk && input->rel.stick_x == 0 && input->rel.stick_y == 0))) {
        BanjoActions_StepJumpClip(&action, ticks, 0.0f, true, true);
    } else if (ground) {
        command = BanjoActions_StepGround(&action, &buttons, ticks);
        if (previous.pose == BANJO_ACTION_POUND_REBOUND && action.pose == BANJO_ACTION_POUND_LAND) {
            Player_BanjoResetFall(player);
        }
    } else {
        if (action.pose == BANJO_ACTION_FLIGHT && action.flightLaunching &&
            (player->actor.velocity.y <= 0.0f || buttons.hitCeiling)) {
            action.flightLaunching = false;
        }
        BanjoActions_StepAir(&action, &buttons, ticks);
        if (action.pose == BANJO_ACTION_JUMP) {
            BanjoActions_StepJumpClip(&action, ticks, player->actor.world.pos.y - player->actor.floorHeight,
                                      player->actor.velocity.y < 0.0f, false);
        }
    }
    if (action.pose == BANJO_ACTION_ROLL) {
        // Flat-ground BK friction approaches the target by 0.29 per 30 Hz step.
        const float alpha = fminf(1.0f, 0.29f * (float)ticks * 0.5f);
        const float target = BanjoActions_RollPhase(action.ticks) < BANJO_ROLL_RELEASE_PHASE ? BANJO_ROLL_SPEED : 0.0f;
        sBanjoControls.rollSpeed = rollSpeed + (target - rollSpeed) * alpha;
    }
    if (sBanjoPad.tracePress != 0) {
        LUSLOG_INFO("[BanjoAction] %s scene=%d room=%d frame=%u A=%d B=%d actionA=%d actionB=%d ground=%d walk=%d "
                    "air=%d contextA=%d jumpAllowed=%d rollFloor=%d crouch=%d shoulderL=%d command=%s pose=%d "
                    "pressed=0x%X actionPress=0x%X",
                    BANJO_PLAYER_HOST, BANJO_PLAYER_SCENE(play), play->roomCtx.curRoom.num, frame,
                    (sBanjoPad.tracePress & BTN_A) != 0, (sBanjoPad.tracePress & BTN_B) != 0, pressA,
                    buttons.attackPressed, ground, canWalk, canAir, contextPressed, takeoffOffered,
                    Player_BanjoCanRoll(), crouch, holdL, Player_BanjoCommandName(command), action.pose,
                    sBanjoPad.tracePress, press);
    }

    Player_BanjoClearButtons(input, BANJO_EQUIPMENT_BUTTONS);
    if (contextPressed) {
        input->cur.button |= held & BTN_A;
        input->press.button |= BTN_A;
    } else if (canWalk || canAir || commandRoll) {
        Player_BanjoClearButtons(input, BTN_A);
    }
    sBanjoControls.controls = true;
    sBanjoControls.holdL = holdL;
    sBanjoControls.trotChord = trotChord;
    sBanjoControls.talonTrot = Player_BanjoTrotHeld(trotChord, held);
    sBanjoControls.flightStickX = CLAMP(input->rel.stick_x / 60.0f, -1.0f, 1.0f);
    sBanjoControls.flightStickY = CLAMP(input->rel.stick_y / 60.0f, -1.0f, 1.0f);
    sBanjoControls.flightSharpTurn = (sBanjoPad.held & (BTN_Z | BTN_L)) == BTN_Z;
    sBanjoControls.jumpHeld = holdA && ((takeoff && !crouch) || (!ground && jumpHeld && canAir));
    sBanjoControls.takeoffOffered = takeoffAllowed;
    // The textbox cooldown masks A, B and C-Up together.
    sBanjoControls.actionButtonsEnabled = (sBanjoPad.actionMask & BTN_A) != 0;
    sBanjoControls.flightStarted = !wasFlying && action.pose == BANJO_ACTION_FLIGHT;
    if (sBanjoControls.flightStarted) {
        action.flightLaunching = ground;
        action.flightBoostTicks = 0;
        action.flightDartCooldown = BANJO_FLIGHT_DART_COOLDOWN_TICKS;
        action.wingPhase = 0.0f;
    }
    // Detect cue boundaries here so a variable update rate can't skip a sound.
    // Play them after the native action has confirmed that Banjo can still move.
    sBanjoControls.forwardWindup = action.pose == BANJO_ACTION_EGG_FORWARD &&
                                   previous.pose == BANJO_ACTION_EGG_FORWARD && previous.ticks < 3 && action.ticks >= 3;
    sBanjoControls.dartStarted = action.pose == BANJO_ACTION_DART && previous.pose != BANJO_ACTION_DART;
    sBanjoControls.poundStarted = action.pose == BANJO_ACTION_POUND && previous.pose != BANJO_ACTION_POUND;
    sBanjoControls.poundDescent = action.pose == BANJO_ACTION_POUND && previous.ticks < BANJO_POUND_WINDUP_TICKS &&
                                  action.ticks >= BANJO_POUND_WINDUP_TICKS;
    if (action.pose == BANJO_ACTION_FLIGHT) {
        sBanjoControls.wingBeat = sBanjoControls.flightStarted || action.flightBoostTicks > previous.flightBoostTicks ||
                                  (previous.pose == BANJO_ACTION_FLIGHT &&
                                   BanjoActions_Crossed(previous.wingPhase, action.wingPhase, 0.1358f));
    } else if (BanjoActions_IsFlap(action.pose)) {
        sBanjoControls.flapStarted = !BanjoActions_IsFlap(previous.pose);
        sBanjoControls.flapLift = previous.pose == BANJO_ACTION_FLAP_ENTER && action.pose == BANJO_ACTION_FLAP;
        sBanjoControls.wingBeat = !sBanjoControls.flapStarted && previous.ticks < 5 && action.ticks >= 5;
        sBanjoControls.flapEffort = previous.pose == BANJO_ACTION_FLAP && action.ticks > 42 && !action.wingsReleased &&
                                    BanjoActions_Crossed(previous.wingPhase, action.wingPhase, 0.5698f);
    }
    sBanjoControls.flipStarted = action.pose == BANJO_ACTION_FLIP_ENTER && previous.pose != action.pose;
    sBanjoControls.flipSwipe = previous.pose == BANJO_ACTION_FLIP_ENTER && action.pose == previous.pose &&
                               BanjoActions_FlipEntryPhase(previous.ticks) < 0.2394f &&
                               BanjoActions_FlipEntryPhase(action.ticks) >= 0.2394f;
    sBanjoControls.action = action;

    if (action.pose == BANJO_ACTION_CROUCH || BanjoActions_IsPoundGrounded(action.pose) ||
        BanjoActions_IsEgg(action.pose) || (ground && BanjoActions_IsFlip(action.pose))) {
        BANJO_PLAYER_STOP(player);
    }
    return command;
}

static void Player_BanjoResetFall(Player* player) {
    player->fallStartHeight = (s16)CLAMP(player->actor.world.pos.y, -32768.0f, 32767.0f);
    player->fallDistance = 0;
}

static void Player_BanjoTraceStart(const PlayState* play, const Player* player, BanjoCommand command, bool started) {
    if (sBanjoPad.traceEnabled) {
        LUSLOG_INFO("[BanjoAction] %s frame=%u command=%s started=%d speed=%.2f velocityY=%.2f", BANJO_PLAYER_HOST,
                    play->gameplayFrames, Player_BanjoCommandName(command), started, BANJO_PLAYER_SPEED(player),
                    player->actor.velocity.y);
    }
}

static bool Player_BanjoRunCommand(PlayState* play, Player* player, BanjoCommand command) {
    if (command == BANJO_COMMAND_NONE) {
        return false;
    }
    if (Player_BanjoOnLand(player)) {
        if (command == BANJO_COMMAND_POUND_IMPACT && Player_BanjoIsAerial(player)) {
            player->actor.velocity.y = 0.0f;
            Player_BanjoResetFall(player);
            Player_BanjoAirHit(play, player, true);
            Player_BanjoTraceStart(play, player, command, true);
            BanjoSfx_Play(BANJO_SFX_POUND_IMPACT);
            return false;
        }
        if (command == BANJO_COMMAND_POUND_REBOUND) {
            const bool started = Player_BanjoCanTakeOff(play, player) && Player_BanjoTakeOff(play, player, false);
            if (started) {
                player->actor.velocity.y = BANJO_POUND_REBOUND_SPEED;
            } else {
                BanjoActions_SetPose(&sBanjoControls.action, BANJO_ACTION_POUND_LAND);
            }
            Player_BanjoTraceStart(play, player, command, started);
            return started;
        }
        if (Player_BanjoIsLocomotion(player) || (command == BANJO_COMMAND_JUMP && Player_BanjoIsCommandRoll(player))) {
            switch (command) {
                case BANJO_COMMAND_JUMP:
                    if (Player_BanjoTakeOff(play, player, sBanjoControls.flightStarted)) {
                        Player_BanjoTraceStart(play, player, command, true);
                        if (!sBanjoControls.flightStarted) {
                            BanjoSfx_Play(BANJO_SFX_JUMP);
                        }
                        return true;
                    }
                    break;
                case BANJO_COMMAND_FLIP:
                    if (Player_BanjoCanTakeOff(play, player) && Player_BanjoTakeOff(play, player, false)) {
                        player->actor.velocity.y = BANJO_FLIP_LAUNCH_SPEED;
                        Player_BanjoTraceStart(play, player, command, true);
                        BanjoSfx_Play(BANJO_SFX_FLIP_LAUNCH);
                        return true;
                    }
                    break;
                case BANJO_COMMAND_ROLL:
                    if (!Player_BanjoCanRoll()) {
                        break;
                    }
                    BANJO_PLAYER_START_ROLL(play, player);
                    if (Player_BanjoIsCommandRoll(player)) {
                        BanjoSfx_Play(BANJO_SFX_ROLL);
                    } else {
                        // The roll's first update already yielded to a host interrupt.
                        BanjoActions_SetPose(&sBanjoControls.action, BANJO_ACTION_NONE);
                    }
                    Player_BanjoTraceStart(play, player, command, Player_BanjoIsCommandRoll(player));
                    return true;
                case BANJO_COMMAND_REAR_EGG:
                case BANJO_COMMAND_FORWARD_EGG: {
                    const bool forward = command == BANJO_COMMAND_FORWARD_EGG;
                    const bool launched =
                        BanjoMask_LaunchEgg(play, player, forward ? BANJO_EGG_FORWARD : BANJO_EGG_REAR);
                    Player_BanjoTraceStart(play, player, command, launched);
                    if (launched) {
                        BanjoSfx_Play(forward ? BANJO_SFX_FORWARD_EGG : BANJO_SFX_REAR_EGG);
                    }
                    return false;
                }
                default:
                    break;
            }
        }
    }
    Player_BanjoTraceStart(play, player, command, false);
    BanjoActions_SetPose(&sBanjoControls.action, BANJO_ACTION_NONE);
    return false;
}

static void Player_BanjoDriveFlight(PlayState* play, Player* player, bool ceiling) {
    BanjoPlayerControls* controls = &sBanjoControls;
    BanjoActionState* action = &controls->action;
    const bool wall = (player->actor.bgCheckFlags & BGCHECKFLAG_WALL) != 0;
    const float ticks = Player_BanjoTickUnits();
    if (controls->flightStarted) {
        BanjoSfx_Play(BANJO_SFX_KAZOOIE_OUT);
        BanjoSfx_Play(BANJO_SFX_FLIGHT_LIFTOFF);
        player->actor.velocity.y = fmaxf(player->actor.velocity.y, 0.0f);
    }
    if (controls->wingBeat) {
        BanjoSfx_Play(BANJO_SFX_FLIGHT_WING);
    }

    if (action->pose == BANJO_ACTION_DART) {
        controls->flightRoll = 0.0f;
        const bool launched = action->ticks >= BANJO_DART_WINDUP_TICKS;
        const float speed = launched ? BANJO_FLIGHT_DART_SPEED : 0.0f;
        BANJO_PLAYER_SET_SPEED(player, speed * cosf(controls->flightPitch));
        player->actor.velocity.y = -speed * sinf(controls->flightPitch);
        if (launched) {
            Player_BanjoAirHit(play, player, false);
        }
        if (controls->dartStarted) {
            BanjoSfx_Play(BANJO_SFX_DART);
        }
    } else {
        if (ceiling) {
            action->flightBoostTicks = 0;
            player->actor.velocity.y = fminf(player->actor.velocity.y, 0.0f);
        }
        const float turn = fabsf(controls->flightStickX) > 0.10f ? controls->flightStickX : 0.0f;
        const float stickPitch = fabsf(controls->flightStickY) > 0.10f ? controls->flightStickY : 0.0f;
        const bool boosting = action->flightBoostTicks > 0;
        // The stick steers relative to the current heading. Neutral keeps moving forward.
        // A wing beat pitches up and provides a finite burst of lift.
        const float turnRate = controls->flightSharpTurn ? 364.0f : 182.0f;
        controls->airYaw = (s16)(controls->airYaw + (s32)lroundf(turn * ticks * turnRate));
        const float bankTarget = -turn * (controls->flightSharpTurn ? 1.30f : 1.10f);
        const float bankStep = 0.09f * ticks;
        controls->flightRoll += CLAMP(bankTarget - controls->flightRoll, -bankStep, bankStep);
        const float stickAngle = stickPitch * (stickPitch > 0.0f ? BANJO_FLIGHT_DIVE_ANGLE : BANJO_FLIGHT_CLIMB_ANGLE);
        const float pitchTarget = CLAMP(stickAngle - (boosting ? 0.52f : 0.0f),
                                        -BANJO_FLIGHT_CLIMB_ANGLE, BANJO_FLIGHT_DIVE_ANGLE);
        const float pitchStep = (boosting ? 0.08f : 0.05f) * ticks;
        controls->flightPitch += CLAMP(pitchTarget - controls->flightPitch, -pitchStep, pitchStep);

        const float dive = fmaxf(0.0f, controls->flightPitch) / BANJO_FLIGHT_DIVE_ANGLE;
        const float pull = fmaxf(0.0f, -controls->flightPitch) / BANJO_FLIGHT_CLIMB_ANGLE;
        const float targetSpeed = BANJO_FLIGHT_CRUISE_SPEED + (2.6f - 8.0f * dive) * dive - 5.4f * pull;
        const float speedStep = 0.45f * ticks;
        const float speed = BANJO_PLAYER_SPEED(player);
        BANJO_PLAYER_SET_SPEED(player, wall ? 0.0f : speed + CLAMP(targetSpeed - speed, -speedStep, speedStep));
        if (boosting) {
            player->actor.velocity.y = fmaxf(player->actor.velocity.y, 400.0f * BANJO_ACTOR_SPEED);
        }
    }
    player->yaw = controls->airYaw;
    player->actor.shape.rot.y = controls->airYaw;
    BANJO_PLAYER_LOCK_AIR_YAW(player);
    Player_BanjoResetFall(player);
}

static void Player_BanjoDriveMotion(PlayState* play, Player* player, s16 stickYaw, float stickMagnitude) {
    BanjoActionState* action = &sBanjoControls.action;
    if (!Player_BanjoControlsThisFrame(play, player)) {
        return;
    }
    // A native landing can enter the roll after input dispatch. The roll's
    // native voice is suppressed whenever Banjo presents that action.
    if (!sBanjoControls.rolling && player->actionFunc == BANJO_PLAYER_ROLL && Player_BanjoOnLand(player) &&
        !BANJO_PLAYER_BONKED(player)) {
        sBanjoControls.rolling = true;
        Player_BanjoTraceStart(play, player, BANJO_COMMAND_ROLL, true);
        BanjoSfx_Play(BANJO_SFX_ROLL);
    }
    if (BanjoActions_IsFlip(action->pose)) {
        if (sBanjoControls.flipStarted) {
            BanjoSfx_Play(BANJO_SFX_KAZOOIE_OUT);
        }
        if (sBanjoControls.flipSwipe) {
            BanjoSfx_Play(BANJO_SFX_FLIP_SWIPE);
        }
        if (Player_BanjoOnLand(player)) {
            BANJO_PLAYER_STOP(player);
        } else if (Player_BanjoIsAerial(player)) {
            if (player->actor.bgCheckFlags & BGCHECKFLAG_CEILING) {
                player->actor.velocity.y = fminf(0.0f, player->actor.velocity.y);
            }
            if (stickMagnitude > 0.0f) {
                player->yaw = stickYaw;
                BANJO_PLAYER_LOCK_AIR_YAW(player);
            }
            const float speed =
                stickMagnitude > 0.0f ? 80.0f + 120.0f * CLAMP(stickMagnitude / 60.0f, 0.0f, 1.0f) : 0.0f;
            BANJO_PLAYER_SET_SPEED(player, speed * BANJO_WORLD_SCALE / 30.0f);
        }
        return;
    }
    if (!BanjoActions_IsAerial(action->pose)) {
        if (Player_BanjoOnLand(player) && Player_BanjoIsLocomotion(player) &&
            (action->pose == BANJO_ACTION_CROUCH || BanjoActions_IsPoundGrounded(action->pose) ||
             BanjoActions_IsEgg(action->pose))) {
            BANJO_PLAYER_STOP(player);
        }
        if (sBanjoControls.forwardWindup && Player_BanjoOnLand(player) && Player_BanjoIsLocomotion(player)) {
            BanjoSfx_Play(BANJO_SFX_FORWARD_WINDUP);
        }
        return;
    }
    if (!Player_BanjoIsAerial(player) || Player_BanjoOnLand(player) || (player->stateFlags1 & BANJO_PLAYER_IN_WATER) ||
        play->transitionTrigger != TRANS_TRIGGER_OFF) {
        BanjoActions_SetPose(action, BANJO_ACTION_NONE);
        return;
    }

    const bool ceiling = (player->actor.bgCheckFlags & BGCHECKFLAG_CEILING) != 0;
    if (BanjoActions_IsFlap(action->pose)) {
        if (sBanjoControls.flapStarted) {
            BanjoSfx_Play(BANJO_SFX_KAZOOIE_OUT);
            player->actor.velocity.y = 0.0f;
        }
        if (sBanjoControls.wingBeat) {
            BanjoSfx_Play(BANJO_SFX_FLAP);
        }
        if (sBanjoControls.flapEffort) {
            BanjoSfx_Play(BANJO_SFX_FLAP_EFFORT);
        }
        if (sBanjoControls.flapLift && !ceiling) {
            player->actor.velocity.y = BANJO_FLAP_LAUNCH_SPEED;
        } else if (ceiling) {
            player->actor.velocity.y = fminf(0.0f, player->actor.velocity.y);
        }
        if (!action->wingsReleased) {
            // After the fourth native wing cycle Banjo loses forward speed while gliding.
            if (action->wingCycles >= 4) {
                const float limit = 0.35f * 500.0f * BANJO_WORLD_SCALE / 30.0f;
                BANJO_PLAYER_SET_SPEED(player, fminf(BANJO_PLAYER_SPEED(player), limit));
            }
            Player_BanjoResetFall(player);
        }
        return;
    }
    if (action->pose == BANJO_ACTION_POUND) {
        if (sBanjoControls.poundStarted) {
            BanjoSfx_Play(BANJO_SFX_KAZOOIE_OUT);
        }
        if (sBanjoControls.poundDescent) {
            BanjoSfx_Play(BANJO_SFX_POUND_FALL);
        }
        BANJO_PLAYER_STOP(player);
        const float speedY = action->ticks < BANJO_POUND_WINDUP_TICKS ? 0.0f : -17.0f;
        player->actor.velocity.y = speedY - player->actor.gravity;
        Player_BanjoResetFall(player);
        return;
    }
    if (action->pose == BANJO_ACTION_POUND_REBOUND) {
        BANJO_PLAYER_STOP(player);
        if (ceiling) {
            player->actor.velocity.y = fminf(player->actor.velocity.y, 0.0f);
        }
        Player_BanjoResetFall(player);
        return;
    }

    Player_BanjoDriveFlight(play, player, ceiling);
}

#undef BANJO_PLAYER_HOST
#undef BANJO_PLAYER_SCENE
#undef BANJO_PLAYER_IN_WATER
#undef BANJO_PLAYER_ROLL
#undef BANJO_PLAYER_BONKED
#undef BANJO_PLAYER_START_ROLL
#undef BANJO_PLAYER_STOP
#undef BANJO_PLAYER_SPEED
#undef BANJO_PLAYER_SET_SPEED
#undef BANJO_PLAYER_LOCK_AIR_YAW
