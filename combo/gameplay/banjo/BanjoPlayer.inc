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
    bool holdA;
    bool holdL;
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
    s16 airYaw;
    float rollSpeed;
    BanjoActionState action;
} BanjoPlayerControls;

static BanjoPlayerControls sBanjoControls;

enum {
    BANJO_EQUIPMENT_BUTTONS = BTN_B | BTN_L | BTN_R | BTN_CUP | BTN_CLEFT | BTN_CDOWN | BTN_CRIGHT | BTN_DUP |
                              BTN_DLEFT | BTN_DDOWN | BTN_DRIGHT,
    BANJO_ACTION_BUTTONS = BTN_A | BTN_B | BTN_L | BTN_R | BTN_CUP,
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

static unsigned Player_BanjoTickUnits(void) {
    return R_UPDATE_RATE > 0 ? R_UPDATE_RATE : 1;
}

static void Player_BanjoMoveWithGravity(PlayState* play, Player* player, void (*integrate)(Actor*)) {
    const float hostGravity = player->actor.gravity;
    BanjoActionState* action = &sBanjoControls.action;
    // Both engines integrate velocity before dispatching this frame's player action.
    if (Player_BanjoHasPad(play, player) && Player_BanjoSameRoom(play, player) &&
        play->gameplayFrames - sBanjoControls.frame == 1 && Player_BanjoIsAerial(player) &&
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
        }
        if (gravity != 0.0f) {
            player->actor.gravity = gravity * BANJO_WORLD_SCALE / (30.0f * 60.0f) * Player_BanjoTickUnits();
            if (terminal < 0.0f) {
                player->actor.velocity.y =
                    fmaxf(player->actor.velocity.y, terminal * BANJO_WORLD_SCALE / 30.0f - player->actor.gravity);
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
    return player != NULL && Player_BanjoControlsThisFrame(play, player) && sBanjoControls.holdL;
}

bool BanjoMask_IsTalonTrotting(const PlayState* play, const Player* player) {
    return BanjoMask_OwnsCameraShoulder(play, player) && Player_BanjoOnLand(player) &&
           Player_BanjoIsLocomotion(player) && sBanjoControls.action.pose == BANJO_ACTION_NONE;
}

static void Player_BanjoFilterMovementInput(const PlayState* play, const Player* player, Input* input,
                                            bool contextAction) {
    if (Player_BanjoHasPad(play, player) && Player_BanjoOnLand(player) && Player_BanjoIsLocomotion(player) &&
        !(contextAction && (sBanjoPad.actionPress & BTN_A)) &&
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
        const bool rolling = Player_BanjoIsCommandRoll(player) && Player_BanjoRollActive(play, player);
        if ((!rolling && !Player_BanjoIsLocomotion(player)) || BanjoActions_IsEgg(action->pose) ||
            action->pose == BANJO_ACTION_POUND_LAND || BanjoActions_IsFlip(action->pose)) {
            return hud;
        }
        if (action->pose == BANJO_ACTION_CROUCH) {
            if (sBanjoControls.takeoffOffered) {
                hud.a = BANJO_HUD_JUMP;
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
                if (sBanjoControls.holdL) {
                    if (!(player->actor.bgCheckFlags & BGCHECKFLAG_CEILING)) {
                        hud.a = BANJO_HUD_CLIMB;
                    }
                    if (!(player->actor.bgCheckFlags & BGCHECKFLAG_WALL)) {
                        hud.b = BANJO_HUD_DART;
                    }
                }
                break;
            case BANJO_ACTION_FLAP_ENTER:
            case BANJO_ACTION_FLAP:
            case BANJO_ACTION_JUMP:
            case BANJO_ACTION_NONE:
                if (sBanjoControls.holdL) {
                    hud.a = BANJO_HUD_FLY;
                } else if (BanjoActions_IsFlap(action->pose)) {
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
    } else if (!ground || (action->pose != BANJO_ACTION_POUND_LAND && !Player_BanjoIsLocomotion(player))) {
        return BANJO_ACTION_NONE;
    }
    if (phase != NULL) {
        *phase = BanjoActions_Phase(action);
    }
    return action->pose;
}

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
    const bool continuous = sameRoom && frame - sBanjoControls.frame == 1;
    const bool rolling = sameRoom && sBanjoControls.rolling && player->actionFunc == BANJO_PLAYER_ROLL;
    const bool commandRoll =
        continuous && Player_BanjoIsCommandRoll(player) && sBanjoControls.action.pose == BANJO_ACTION_ROLL;
    const float rollSpeed = commandRoll ? sBanjoControls.rollSpeed : BANJO_PLAYER_SPEED(player);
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
    const bool crouch = CHECK_BTN_ALL(held, BTN_R);
    const bool canWalk = ground && Player_BanjoIsLocomotion(player);
    const bool canAir = !(player->stateFlags1 & BANJO_PLAYER_IN_WATER) && Player_BanjoIsAerial(player);
    const bool forwardEgg = canWalk && crouch && !pressA && CHECK_BTN_ALL(press, BTN_CUP);
    const bool eggInProgress = BanjoActions_IsEgg(action.pose);
    const bool interaction = (canWalk || (ground && commandRoll)) && contextAction;
    const bool freeToJump =
        (canWalk || (ground && commandRoll)) && !interaction && Player_BanjoCanTakeOff(play, player);
    const bool takeoffOffered = freeToJump && !eggInProgress && (!crouch || canWalk);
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
        .jumpHeld = holdA,
        .flipAllowed = freeToJump && canWalk,
        .attackPressed = CHECK_BTN_ALL(press, BTN_B),
        .poundPressed = CHECK_BTN_ALL(press, BTN_R),
        .forwardEggPressed = forwardEgg,
        .hitWall = (player->actor.bgCheckFlags & BGCHECKFLAG_WALL) != 0,
    };
    const unsigned ticks = Player_BanjoTickUnits();
    BanjoCommand command = BANJO_COMMAND_NONE;
    if (commandRoll && contextPressed) {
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
    } else {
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
                    "air=%d contextA=%d jumpAllowed=%d rollFloor=%d crouch=%d flightHeld=%d command=%s pose=%d "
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
    sBanjoControls.holdA = holdA;
    sBanjoControls.holdL = holdL;
    sBanjoControls.jumpHeld = holdA && ((takeoff && !crouch) || (!ground && jumpHeld && canAir));
    sBanjoControls.takeoffOffered = freeToJump && !BanjoActions_IsEgg(action.pose);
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

    if (action.pose == BANJO_ACTION_CROUCH || action.pose == BANJO_ACTION_POUND_LAND ||
        BanjoActions_IsEgg(action.pose) || (ground && BanjoActions_IsFlip(action.pose))) {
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
            Player_BanjoResetFall(player);
            Player_BanjoAirHit(play, player, true);
            Player_BanjoTraceStart(play, player, command, true);
            BanjoSfx_Play(BANJO_SFX_POUND_IMPACT);
            return false;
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
        const float step = Player_BanjoTickUnits() * 0.28f;
        speedY += CLAMP(targetY - speedY, -step, step);
    }
    // The native mover applies its normal gravity and handles wall, ceiling, water and floor collision.
    player->actor.velocity.y = speedY - player->actor.gravity;
    Player_BanjoResetFall(player);
    if (dart) {
        Player_BanjoAirHit(play, player, false);
    }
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
