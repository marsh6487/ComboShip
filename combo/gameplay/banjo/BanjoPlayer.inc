#include "BanjoActions.h"
#include "BanjoSfx.h"

typedef struct {
    const PlayState* play;
    const Player* player;
    s32 scene;
    s32 room;
    u32 frame;
    bool controls;
    bool holdA;
    bool holdL;
    bool jumpHeld;
    bool flightStarted;
    bool forwardWindup;
    bool flapStarted;
    bool flapEffort;
    bool wingBeat;
    bool dartStarted;
    bool poundStarted;
    bool poundDescent;
    bool rolling;
    bool takeoffOffered;
    s16 airYaw;
    BanjoActionState action;
} BanjoPlayerControls;

static BanjoPlayerControls sBanjoControls;

enum {
    BANJO_EQUIPMENT_BUTTONS =
        BTN_B | BTN_L | BTN_R | BTN_CUP | BTN_CLEFT | BTN_CDOWN | BTN_CRIGHT | BTN_DUP | BTN_DLEFT | BTN_DDOWN | BTN_DRIGHT,
    BANJO_ACTION_BUTTONS = BTN_A | BTN_B | BTN_L | BTN_R | BTN_CUP,
};

static struct {
    const PlayState* play;
    const Player* player;
    u32 held;
    u32 previous;
    u32 pressed;
    u32 released;
    u32 actionMask;
} sBanjoPad;

static bool Player_BanjoCanReadInput(PlayState* play, Player* player) {
    return play->transitionTrigger == TRANS_TRIGGER_OFF && play->transitionMode == TRANS_MODE_OFF &&
           !Play_InCsMode(play) && !(player->actor.flags & ACTOR_FLAG_TALK) &&
           Message_GetState(&play->msgCtx) == TEXT_STATE_NONE && Player_BanjoHasGameplayInput(play, player);
}

static void Player_BanjoClearButtons(Input* input, u32 mask) {
    input->cur.button &= ~mask;
    input->press.button &= ~mask;
    input->rel.button &= ~mask;
}

static void Player_BanjoBeginInput(PlayState* play, Player* player) {
    if (player != GET_PLAYER(play) || !BanjoMask_CanControl(play, player) || !Player_BanjoCanReadInput(play, player)) {
        return;
    }

    // Some equipment hooks use the pad before Player_UpdateCommon copies it.
    // Reserve Banjo's buttons for this player update and restore them for the rest of the game.
    Input* pad = &play->state.input[0];
    sBanjoPad.play = play;
    sBanjoPad.player = player;
    sBanjoPad.held = pad->cur.button;
    sBanjoPad.previous = pad->prev.button;
    sBanjoPad.pressed = pad->press.button;
    sBanjoPad.released = pad->rel.button;
    sBanjoPad.actionMask = player->textboxBtnCooldownTimer == 0 ? BANJO_ACTION_BUTTONS : BTN_R | BTN_L;
    Player_BanjoClearButtons(pad, BANJO_EQUIPMENT_BUTTONS);
}

static void Player_BanjoEndInput(PlayState* play, const Player* player) {
    if (sBanjoPad.play != play || sBanjoPad.player != player) {
        return;
    }
    Input* pad = &play->state.input[0];
    Player_BanjoClearButtons(pad, BANJO_EQUIPMENT_BUTTONS);
    pad->cur.button |= sBanjoPad.held & BANJO_EQUIPMENT_BUTTONS;
    pad->press.button |= sBanjoPad.pressed & BANJO_EQUIPMENT_BUTTONS;
    pad->rel.button |= sBanjoPad.released & BANJO_EQUIPMENT_BUTTONS;
    sBanjoPad.play = NULL;
    sBanjoPad.player = NULL;
}

static bool Player_BanjoHasPad(const PlayState* play, const Player* player) {
    return sBanjoPad.play == play && sBanjoPad.player == player;
}

static u32 Player_BanjoPadPress(void) {
    return (sBanjoPad.pressed | (sBanjoPad.held & ~sBanjoPad.previous)) & sBanjoPad.actionMask;
}

static void Player_BanjoFilterTargetInput(const PlayState* play, const Player* player, Input* input) {
    if (Player_BanjoHasPad(play, player) && (sBanjoPad.held & BTN_L)) {
        // If L and Z share a physical binding, use that shoulder for Banjo's move.
        Player_BanjoClearButtons(input, BTN_L | BTN_Z);
    }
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

bool BanjoMask_OwnsCameraShoulder(const PlayState* play, const Player* player) {
    return player != NULL && Player_BanjoControlsThisFrame(play, player) && sBanjoControls.holdL;
}

bool BanjoMask_IsTalonTrotting(const PlayState* play, const Player* player) {
    return BanjoMask_OwnsCameraShoulder(play, player) && Player_BanjoOnLand(player) &&
           Player_BanjoIsLocomotion(player) && sBanjoControls.action.pose == BANJO_ACTION_NONE;
}

static void Player_BanjoFilterMovementInput(const PlayState* play, const Player* player, Input* input,
                                            bool contextAction) {
    if (Player_BanjoHasPad(play, player) && Player_BanjoOnLand(player) && Player_BanjoIsLocomotion(player) &&
        !(contextAction && (Player_BanjoPadPress() & BTN_A)) &&
        ((sBanjoPad.held & BTN_R) ||
         (Player_BanjoSameRoom(play, player) && play->gameplayFrames - sBanjoControls.frame == 1 &&
          BanjoActions_IsEgg(sBanjoControls.action.pose)))) {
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
    const BanjoActionState* action = &sBanjoControls.action;
    if (Player_BanjoOnLand(player)) {
        if (!Player_BanjoIsLocomotion(player) || BanjoActions_IsEgg(action->pose) ||
            action->pose == BANJO_ACTION_POUND_LAND) {
            return hud;
        }
        if (action->pose == BANJO_ACTION_CROUCH) {
            hud.b = BANJO_HUD_TOSS_EGG;
            hud.forwardEgg = true;
            return hud;
        }
        if (sBanjoControls.takeoffOffered && Player_BanjoCanTakeOff(play, player)) {
            hud.a = sBanjoControls.holdL ? BANJO_HUD_FLY : BANJO_HUD_JUMP;
        }
        if (Player_BanjoCanRoll()) {
            hud.b = BANJO_HUD_ROLL;
        }
    } else if (!(player->stateFlags1 & BANJO_PLAYER_IN_WATER) && Player_BanjoIsAerial(player)) {
        switch (action->pose) {
            case BANJO_ACTION_FLIGHT:
                if (sBanjoControls.holdL) {
                    if (!(player->actor.bgCheckFlags & BGCHECKFLAG_CEILING)) {
                        hud.a = BANJO_HUD_CLIMB;
                    }
                    if (!(player->actor.bgCheckFlags & BGCHECKFLAG_WALL)) {
                        hud.b = BANJO_HUD_DART;
                    }
                }
                break;
            case BANJO_ACTION_FLAP:
            case BANJO_ACTION_NONE:
                if (sBanjoControls.holdL) {
                    hud.a = BANJO_HUD_FLY;
                } else if (action->pose == BANJO_ACTION_FLAP) {
                    hud.a = BANJO_HUD_GLIDE;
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
    if (BanjoActions_IsAerial(action->pose)) {
        if (ground || !Player_BanjoIsAerial(player)) {
            return BANJO_ACTION_NONE;
        }
    } else if (!ground || (action->pose != BANJO_ACTION_POUND_LAND && !Player_BanjoIsLocomotion(player))) {
        return BANJO_ACTION_NONE;
    }
    if (phase != NULL) {
        *phase = BanjoActions_Phase(action);
    }
    return action->pose;
}

static BanjoCommand Player_BanjoUpdateControls(PlayState* play, Player* player, Input* input, bool contextAction) {
    if (player != GET_PLAYER(play)) {
        return BANJO_COMMAND_NONE;
    }
    const u32 frame = play->gameplayFrames;
    const bool ground = Player_BanjoOnLand(player);
    const bool continuous = Player_BanjoSameRoom(play, player) && frame - sBanjoControls.frame == 1;
    const bool rolling = continuous && sBanjoControls.rolling && player->actionFunc == BANJO_PLAYER_ROLL;
    const bool jumpHeld = continuous && sBanjoControls.jumpHeld;
    const BanjoActionState previous = continuous ? sBanjoControls.action : (BanjoActionState){ 0 };
    BanjoActionState action = previous;
    const bool wasDarting = action.pose == BANJO_ACTION_DART;
    const bool wasFlying = BanjoActions_IsFlying(action.pose);
    const s16 airYaw = wasFlying ? sBanjoControls.airYaw : player->actor.shape.rot.y;

    sBanjoControls = (BanjoPlayerControls){
        .play = play,
        .player = player,
        .scene = BANJO_PLAYER_SCENE(play),
        .room = play->roomCtx.curRoom.num,
        .frame = frame,
        .airYaw = airYaw,
        .action.flapUsed = action.flapUsed && !ground,
        .rolling = rolling,
    };

    if (input == &play->state.input[0] || !Player_BanjoHasPad(play, player) || !Player_BanjoCanReadInput(play, player)) {
        return BANJO_COMMAND_NONE;
    }

    // Use the same controller sample for held modifiers and action edges. Native
    // item hooks receive a filtered copy and can clear or remap its A/B state.
    const u32 press = Player_BanjoPadPress();
    const u32 held = sBanjoPad.held & sBanjoPad.actionMask;
    const bool pressA = CHECK_BTN_ALL(press, BTN_A);
    const bool holdA = CHECK_BTN_ALL(held, BTN_A);
    const bool holdL = CHECK_BTN_ALL(held, BTN_L);
    const bool crouch = CHECK_BTN_ALL(held, BTN_R);
    const bool canWalk = ground && Player_BanjoIsLocomotion(player);
    const bool canAir = !(player->stateFlags1 & BANJO_PLAYER_IN_WATER) && Player_BanjoIsAerial(player);
    const bool forwardEgg = canWalk && crouch && !pressA && CHECK_BTN_ALL(press, BTN_CUP);
    const bool eggInProgress = BanjoActions_IsEgg(action.pose);
    const bool interaction = canWalk && contextAction;
    const bool freeToJump = canWalk && !interaction && Player_BanjoCanTakeOff(play, player);
    const bool takeoffOffered = freeToJump && !crouch && !eggInProgress;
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
        .flightHeld = holdL,
        .flightPressed = holdL && (pressA || (holdA && CHECK_BTN_ALL(press, BTN_L))),
        .jumpPressed = ground ? takeoff : (pressA || hoverFromJump),
        .attackPressed = CHECK_BTN_ALL(press, BTN_B),
        .poundPressed = CHECK_BTN_ALL(press, BTN_R),
        .forwardEggPressed = forwardEgg,
        .hitWall = (player->actor.bgCheckFlags & BGCHECKFLAG_WALL) != 0,
    };
    const unsigned ticks = R_UPDATE_RATE > 0 ? R_UPDATE_RATE : 1;
    BanjoCommand command = BANJO_COMMAND_NONE;
    if (ground) {
        command = BanjoActions_StepGround(&action, &buttons, ticks);
    } else {
        BanjoActions_StepAir(&action, &buttons, ticks);
    }

    Player_BanjoClearButtons(input, BANJO_EQUIPMENT_BUTTONS);
    if (contextPressed) {
        input->cur.button |= held & BTN_A;
        input->press.button |= BTN_A;
    } else if (canWalk || canAir) {
        Player_BanjoClearButtons(input, BTN_A);
    }
    sBanjoControls.controls = true;
    sBanjoControls.holdA = holdA;
    sBanjoControls.holdL = holdL;
    sBanjoControls.jumpHeld = holdA && (takeoff || (!ground && jumpHeld && canAir));
    sBanjoControls.takeoffOffered = takeoffOffered;
    sBanjoControls.flightStarted = !wasFlying && action.pose == BANJO_ACTION_FLIGHT;
    // Detect cue boundaries here so a variable update rate can't skip a sound.
    // Play them after the native action has confirmed that Banjo can still move.
    sBanjoControls.forwardWindup = action.pose == BANJO_ACTION_EGG_FORWARD &&
                                   previous.pose == BANJO_ACTION_EGG_FORWARD && previous.ticks < 3 && action.ticks >= 3;
    sBanjoControls.dartStarted = action.pose == BANJO_ACTION_DART && previous.pose != BANJO_ACTION_DART;
    sBanjoControls.poundStarted = action.pose == BANJO_ACTION_POUND && previous.pose != BANJO_ACTION_POUND;
    sBanjoControls.poundDescent = action.pose == BANJO_ACTION_POUND && previous.ticks < BANJO_POUND_WINDUP_TICKS &&
                                  action.ticks >= BANJO_POUND_WINDUP_TICKS;
    if (action.pose == BANJO_ACTION_FLIGHT) {
        sBanjoControls.wingBeat =
            previous.pose != BANJO_ACTION_FLIGHT || ticks >= BANJO_FLIGHT_CYCLE_TICKS - previous.ticks;
    } else if (action.pose == BANJO_ACTION_FLAP) {
        const unsigned effort = BANJO_FLAP_TICKS / 2;
        sBanjoControls.flapStarted = previous.pose != BANJO_ACTION_FLAP;
        sBanjoControls.wingBeat = !sBanjoControls.flapStarted && previous.ticks < 5 && action.ticks >= 5;
        sBanjoControls.flapEffort = !sBanjoControls.flapStarted && previous.ticks < effort && action.ticks >= effort;
    }
    sBanjoControls.action = action;

    if (action.pose == BANJO_ACTION_CROUCH || action.pose == BANJO_ACTION_POUND_LAND || BanjoActions_IsEgg(action.pose)) {
        BANJO_PLAYER_STOP(player);
    } else if (wasDarting && action.pose == BANJO_ACTION_NONE && canAir && !ground) {
        // Releasing flight during a dart returns to the usual airborne speed.
        BANJO_PLAYER_SET_SPEED(player, buttons.hitWall ? 0.0f : 6.0f);
    }
    return command;
}

static void Player_BanjoResetFall(Player* player) {
    player->fallStartHeight = (s16)CLAMP(player->actor.world.pos.y, -32768.0f, 32767.0f);
    player->fallDistance = 0;
}

static bool Player_BanjoRunCommand(PlayState* play, Player* player, BanjoCommand command) {
    if (command == BANJO_COMMAND_NONE) {
        return false;
    }
    if (Player_BanjoOnLand(player)) {
        if (command == BANJO_COMMAND_POUND_IMPACT && Player_BanjoIsAerial(player)) {
            Player_BanjoResetFall(player);
            Player_BanjoAirHit(play, player, true);
            BanjoSfx_Play(BANJO_SFX_POUND_IMPACT);
            return false;
        }
        if (Player_BanjoIsLocomotion(player)) {
            switch (command) {
                case BANJO_COMMAND_JUMP:
                    if (Player_BanjoTakeOff(play, player)) {
                        if (!sBanjoControls.flightStarted) {
                            BanjoSfx_Play(BANJO_SFX_JUMP);
                        }
                        return true;
                    }
                    break;
                case BANJO_COMMAND_ROLL:
                    BANJO_PLAYER_START_ROLL(play, player);
                    if (player->actionFunc == BANJO_PLAYER_ROLL) {
                        sBanjoControls.rolling = true;
                        BanjoSfx_Play(BANJO_SFX_ROLL);
                        return true;
                    }
                    break;
                case BANJO_COMMAND_REAR_EGG:
                case BANJO_COMMAND_FORWARD_EGG: {
                    const bool forward = command == BANJO_COMMAND_FORWARD_EGG;
                    if (BanjoMask_LaunchEgg(play, player, forward ? BANJO_EGG_FORWARD : BANJO_EGG_REAR)) {
                        BanjoSfx_Play(forward ? BANJO_SFX_FORWARD_EGG : BANJO_SFX_REAR_EGG);
                    }
                    return false;
                }
                default:
                    break;
            }
        }
    }
    BanjoActions_SetPose(&sBanjoControls.action, BANJO_ACTION_NONE);
    return false;
}

static void Player_BanjoDriveMotion(PlayState* play, Player* player, s16 stickYaw, float stickMagnitude) {
    BanjoActionState* action = &sBanjoControls.action;
    if (!Player_BanjoControlsThisFrame(play, player)) {
        return;
    }
    if (!BanjoActions_IsAerial(action->pose)) {
        if (Player_BanjoOnLand(player) && Player_BanjoIsLocomotion(player) &&
            (action->pose == BANJO_ACTION_CROUCH || action->pose == BANJO_ACTION_POUND_LAND ||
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
    if (action->pose == BANJO_ACTION_FLAP) {
        if (sBanjoControls.flapStarted) {
            BanjoSfx_Play(BANJO_SFX_KAZOOIE_OUT);
        }
        if (sBanjoControls.wingBeat) {
            BanjoSfx_Play(BANJO_SFX_FLAP);
        }
        if (sBanjoControls.flapEffort) {
            BanjoSfx_Play(BANJO_SFX_FLAP_EFFORT);
        }
        if (action->ticks == 0 && !ceiling) {
            player->actor.velocity.y = fmaxf(player->actor.velocity.y, 4.0f);
            Player_BanjoResetFall(player);
        } else if (sBanjoControls.holdA && player->actor.velocity.y + player->actor.gravity < -1.8f) {
            player->actor.velocity.y = -1.8f - player->actor.gravity;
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

    const bool dart = action->pose == BANJO_ACTION_DART;
    if (sBanjoControls.flightStarted) {
        BanjoSfx_Play(BANJO_SFX_KAZOOIE_OUT);
        BanjoSfx_Play(BANJO_SFX_FLIGHT_LIFTOFF);
    }
    if (sBanjoControls.wingBeat) {
        BanjoSfx_Play(BANJO_SFX_FLIGHT_WING);
    }
    if (dart && sBanjoControls.dartStarted) {
        BanjoSfx_Play(BANJO_SFX_DART);
    }
    if (!dart && stickMagnitude > 8.0f) {
        Math_ScaledStepToS(&sBanjoControls.airYaw, stickYaw, 0x600);
    }
    player->yaw = sBanjoControls.airYaw;
    player->actor.shape.rot.y = sBanjoControls.airYaw;
    BANJO_PLAYER_LOCK_AIR_YAW(player);
    BANJO_PLAYER_SET_SPEED(player, dart ? 16.0f : 4.0f + CLAMP(stickMagnitude / 60.0f, 0.0f, 1.0f) * 4.0f);

    float speedY = 0.0f;
    if (!dart) {
        speedY = player->actor.velocity.y;
        if (ceiling) {
            speedY = fminf(speedY, 0.0f);
        } else if (sBanjoControls.flightStarted) {
            speedY = fmaxf(speedY, 0.0f);
        }
        const float targetY = sBanjoControls.holdA && !ceiling ? 3.8f : -1.8f;
        const float step = (R_UPDATE_RATE > 0 ? R_UPDATE_RATE : 1) * 0.28f;
        speedY += CLAMP(targetY - speedY, -step, step);
    }
    // The native mover applies its normal gravity and handles wall, ceiling, water and floor collision.
    player->actor.velocity.y = speedY - player->actor.gravity;
    Player_BanjoResetFall(player);
    if (dart) {
        Player_BanjoAirHit(play, player, false);
    }
}

#undef BANJO_PLAYER_SCENE
#undef BANJO_PLAYER_IN_WATER
#undef BANJO_PLAYER_ROLL
#undef BANJO_PLAYER_BONKED
#undef BANJO_PLAYER_START_ROLL
#undef BANJO_PLAYER_STOP
#undef BANJO_PLAYER_SET_SPEED
#undef BANJO_PLAYER_LOCK_AIR_YAW
