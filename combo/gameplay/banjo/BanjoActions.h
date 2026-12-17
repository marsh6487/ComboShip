#ifndef COMBO_BANJO_ACTIONS_H
#define COMBO_BANJO_ACTIONS_H

#include "BanjoMask.h"

#include <math.h>

// BK velocities are world units per second. Both host movers displace
// by actor velocity * (60 Hz tick count / 2), and draw Banjo at scale 0.4.
#define BANJO_WORLD_SCALE 0.4f
#define BANJO_ACTOR_SPEED (BANJO_WORLD_SCALE / 30.0f)
#define BANJO_JUMP_LAUNCH_SPEED (710.0f * BANJO_WORLD_SCALE / 30.0f)
#define BANJO_FLAP_LAUNCH_SPEED (280.0f * BANJO_WORLD_SCALE / 30.0f)
#define BANJO_FLIP_LAUNCH_SPEED (920.0f * BANJO_WORLD_SCALE / 30.0f)
#define BANJO_FLIP_LAUNCH_PHASE 0.1837f
#define BANJO_FLIP_HOLD_PHASE 0.7866f
#define BANJO_FLIP_LAUNCH_TICKS (BANJO_FLIP_LAUNCH_PHASE * 2.3f * 60.0f)
#define BANJO_ROLL_SPEED (600.0f * BANJO_WORLD_SCALE / 30.0f)
#define BANJO_ROLL_RELEASE_PHASE 0.8011f
#define BANJO_ROLL_ACTIVE_TICKS (BANJO_ROLL_RELEASE_PHASE * 54.0f)
#define BANJO_ROLL_MAX_TICKS ((unsigned)(BANJO_ROLL_ACTIVE_TICKS + (1.0f - BANJO_ROLL_RELEASE_PHASE) * 150.0f) + 1u)
#define BANJO_FLIGHT_LAUNCH_SPEED (1200.0f * BANJO_ACTOR_SPEED)
#define BANJO_FLIGHT_CRUISE_SPEED (600.0f * BANJO_ACTOR_SPEED)
#define BANJO_FLIGHT_DART_SPEED 24.0f
#define BANJO_FLIGHT_DIVE_ANGLE 1.20f
#define BANJO_FLIGHT_CLIMB_ANGLE 0.70f
#define BANJO_POUND_REBOUND_SPEED (730.0f * BANJO_ACTOR_SPEED)
#define BANJO_POUND_REBOUND_GRAVITY -2110.0f

// Times are in 60 Hz units. The render clock never advances gameplay.
enum {
    BANJO_CROUCH_TICKS = 8,
    BANJO_EGG_RELEASE_TICKS = 14,
    BANJO_EGG_TOTAL_TICKS = 28,
    BANJO_FLAP_TICKS = 150,
    BANJO_FLAP_DEPLOY_TICKS = 17, // 90 percent of clip 0x18 at 0.3 s
    BANJO_FLIP_LAND_TICKS = 19,
    BANJO_FLIGHT_BOOST_TICKS = 45,
    BANJO_FLIGHT_FLAP_INTERVAL_TICKS = 15,
    BANJO_FLIGHT_DART_COOLDOWN_TICKS = 24,
    BANJO_DART_WINDUP_TICKS = 15,
    BANJO_DART_TICKS = 51,
    BANJO_POUND_WINDUP_TICKS = 6,
    BANJO_POUND_POSE_TICKS = 18,
    BANJO_POUND_IMPACT_TICKS = 6, // BS_F_BBUSTER pauses for 0.09 seconds.
    BANJO_POUND_REBOUND_TICKS = 42,
    BANJO_POUND_LAND_TICKS = 15,
};

typedef enum {
    BANJO_JUMP_RISE,
    BANJO_JUMP_AIR,
    BANJO_JUMP_APPROACH_FAST,
    BANJO_JUMP_APPROACH_SLOW,
    BANJO_JUMP_LONG_FALL,
} BanjoJumpStage;

typedef struct {
    BanjoActionPose pose;
    unsigned ticks;
    bool flapUsed;
    bool jumpCut;
    BanjoJumpStage jumpStage;
    float jumpPhase;
    float wingPhase;
    unsigned wingCycles;
    bool wingsReleased;
    bool flightLaunching;
    unsigned flightBoostTicks;
    unsigned flightDartCooldown;
} BanjoActionState;

typedef struct {
    bool canAct;
    bool canLand;
    bool contextPressed;
    bool crouchHeld;
    bool flightModifier;
    bool flightPressed;
    bool flapPressed;
    bool jumpPressed;
    bool jumpHeld;
    bool flipAllowed;
    bool attackPressed;
    bool poundPressed;
    bool forwardEggPressed;
    bool hitWall;
    bool hitCeiling;
} BanjoActionInput;

typedef enum {
    BANJO_COMMAND_NONE,
    BANJO_COMMAND_ROLL,
    BANJO_COMMAND_JUMP,
    BANJO_COMMAND_REAR_EGG,
    BANJO_COMMAND_FORWARD_EGG,
    BANJO_COMMAND_POUND_IMPACT,
    BANJO_COMMAND_FLIP,
    BANJO_COMMAND_POUND_REBOUND,
} BanjoCommand;

static inline bool BanjoActions_IsEgg(BanjoActionPose pose) {
    return pose == BANJO_ACTION_EGG || pose == BANJO_ACTION_EGG_FORWARD;
}

static inline bool BanjoActions_IsFlying(BanjoActionPose pose) {
    return pose == BANJO_ACTION_FLIGHT || pose == BANJO_ACTION_DART;
}

static inline bool BanjoActions_FlightBoostReady(const BanjoActionState* action) {
    return !action->flightLaunching &&
           action->flightBoostTicks <= BANJO_FLIGHT_BOOST_TICKS - BANJO_FLIGHT_FLAP_INTERVAL_TICKS;
}

static inline bool BanjoActions_IsFlap(BanjoActionPose pose) {
    return pose == BANJO_ACTION_FLAP_ENTER || pose == BANJO_ACTION_FLAP;
}

static inline bool BanjoActions_IsFlipLanding(BanjoActionPose pose) {
    return pose == BANJO_ACTION_FLIP_LAND || pose == BANJO_ACTION_FLIP_LAND_TUCKED;
}

static inline bool BanjoActions_IsFlip(BanjoActionPose pose) {
    return pose == BANJO_ACTION_FLIP_ENTER || pose == BANJO_ACTION_FLIP_HOLD || pose == BANJO_ACTION_FLIP_EXIT ||
           BanjoActions_IsFlipLanding(pose);
}

static inline bool BanjoActions_IsPoundGrounded(BanjoActionPose pose) {
    return pose == BANJO_ACTION_POUND_IMPACT || pose == BANJO_ACTION_POUND_LAND;
}

static inline bool BanjoActions_IsAerial(BanjoActionPose pose) {
    return BanjoActions_IsFlying(pose) || BanjoActions_IsFlap(pose) || pose == BANJO_ACTION_POUND ||
           pose == BANJO_ACTION_POUND_REBOUND;
}

static inline unsigned BanjoActions_Advance(unsigned elapsed, unsigned step, unsigned limit) {
    return elapsed >= limit || step >= limit - elapsed ? limit : elapsed + step;
}

static inline void BanjoActions_SetPose(BanjoActionState* action, BanjoActionPose pose) {
    action->pose = pose;
    action->ticks = 0;
    if (pose == BANJO_ACTION_FLAP_ENTER) {
        action->wingPhase = 0.0f;
        action->wingCycles = 0;
        action->wingsReleased = false;
    }
    if (pose == BANJO_ACTION_JUMP) {
        action->jumpStage = BANJO_JUMP_RISE;
        action->jumpPhase = 0.3f;
        action->jumpCut = false;
    }
}

// BS_31_ROLL runs clip 0x4F at the 0.9-second rate, then plays the
// remaining fraction at the 2.5-second rate with its hitbox disabled.
static inline float BanjoActions_RollPhase(unsigned ticks) {
    if ((float)ticks < BANJO_ROLL_ACTIVE_TICKS) {
        return (float)ticks / 54.0f;
    }
    const float phase = BANJO_ROLL_RELEASE_PHASE + ((float)ticks - BANJO_ROLL_ACTIVE_TICKS) / 150.0f;
    return phase < 1.0f ? phase : 1.0f;
}

// BS_5_JUMP uses ranges of the same clip for rise, suspension and
// approach to the floor. A long drop enters the separate fall clip.
static inline void BanjoActions_StepJumpClip(BanjoActionState* action, unsigned ticks, float height, bool descending,
                                             bool ground) {
    const float dt = (float)ticks / 60.0f;
    if (action->jumpStage == BANJO_JUMP_RISE) {
        if (ground || (descending && height < 130.0f * BANJO_WORLD_SCALE)) {
            action->jumpStage = BANJO_JUMP_APPROACH_FAST;
        } else {
            action->jumpPhase += dt / 1.9f;
            if (action->jumpPhase >= 0.5042f) {
                action->jumpPhase = 0.5042f;
                action->jumpStage = BANJO_JUMP_AIR;
            }
            return;
        }
    }
    if (action->jumpStage == BANJO_JUMP_AIR && height > 500.0f * BANJO_WORLD_SCALE) {
        action->jumpStage = BANJO_JUMP_LONG_FALL;
        action->jumpCut = true;
    }
    if (action->jumpStage == BANJO_JUMP_AIR || action->jumpStage == BANJO_JUMP_LONG_FALL) {
        if (ground || (descending && height < 90.0f * BANJO_WORLD_SCALE)) {
            if (action->jumpStage == BANJO_JUMP_LONG_FALL) {
                action->jumpPhase = 0.6667f;
            }
            action->jumpStage = BANJO_JUMP_APPROACH_SLOW;
        } else {
            if (action->jumpStage == BANJO_JUMP_AIR) {
                action->jumpPhase += dt / 4.0f;
                if (action->jumpPhase > 0.6667f) {
                    action->jumpPhase = 0.6667f;
                }
            }
            return;
        }
    }
    action->jumpPhase += dt / (action->jumpStage == BANJO_JUMP_APPROACH_FAST ? 1.4f : 2.0f);
    if (action->jumpPhase >= 1.0f) {
        action->jumpPhase = 1.0f;
        if (ground) {
            BanjoActions_SetPose(action, BANJO_ACTION_NONE);
        }
    }
}

static inline float BanjoActions_FlipEntryPhase(unsigned ticks) {
    if (ticks < BANJO_FLIP_LAUNCH_TICKS) {
        return (float)ticks / (2.3f * 60.0f);
    }
    return BANJO_FLIP_LAUNCH_PHASE + (ticks - BANJO_FLIP_LAUNCH_TICKS) / (1.9f * 60.0f);
}

static inline bool BanjoActions_Crossed(float previous, float next, float point) {
    return previous <= next ? previous < point && next >= point : previous < point || next >= point;
}

static inline float BanjoActions_Phase(const BanjoActionState* action) {
    switch (action->pose) {
        case BANJO_ACTION_JUMP:
            return action->jumpPhase;
        case BANJO_ACTION_ROLL:
            return BanjoActions_RollPhase(action->ticks);
        case BANJO_ACTION_CROUCH:
            return (float)action->ticks / BANJO_CROUCH_TICKS;
        case BANJO_ACTION_EGG:
        case BANJO_ACTION_EGG_FORWARD:
            return (float)action->ticks / BANJO_EGG_TOTAL_TICKS;
        case BANJO_ACTION_FLAP_ENTER:
            return (float)action->ticks / 18.0f;
        case BANJO_ACTION_FLAP:
        case BANJO_ACTION_FLIP_HOLD:
            return action->wingPhase;
        case BANJO_ACTION_FLIP_ENTER:
            return BanjoActions_FlipEntryPhase(action->ticks);
        case BANJO_ACTION_FLIP_EXIT:
            return (float)action->ticks / 48.0f;
        case BANJO_ACTION_FLIP_LAND:
        case BANJO_ACTION_FLIP_LAND_TUCKED: {
            const float phase = BANJO_FLIP_LAND_START_PHASE + (float)action->ticks / (2.2f * 60.0f);
            return phase < 1.0f ? phase : 1.0f;
        }
        case BANJO_ACTION_FLIGHT:
            return action->wingPhase;
        case BANJO_ACTION_DART:
            return (float)action->ticks / BANJO_DART_TICKS;
        case BANJO_ACTION_POUND:
            return (float)action->ticks / BANJO_POUND_POSE_TICKS;
        case BANJO_ACTION_POUND_REBOUND:
            return (float)action->ticks / BANJO_POUND_REBOUND_TICKS;
        case BANJO_ACTION_POUND_LAND:
            return (float)action->ticks / BANJO_POUND_LAND_TICKS;
        default:
            return 0.0f;
    }
}

static inline BanjoCommand BanjoActions_StepGround(BanjoActionState* action, const BanjoActionInput* input,
                                                   unsigned tickUnits) {
    action->flapUsed = false;
    if (action->pose == BANJO_ACTION_POUND && input->canLand) {
        BanjoActions_SetPose(action, BANJO_ACTION_POUND_IMPACT);
        return BANJO_COMMAND_POUND_IMPACT;
    }
    if (action->pose == BANJO_ACTION_POUND_IMPACT) {
        if (input->contextPressed || !(input->canAct || input->canLand)) {
            BanjoActions_SetPose(action, BANJO_ACTION_NONE);
        } else {
            action->ticks = BanjoActions_Advance(action->ticks, tickUnits, BANJO_POUND_IMPACT_TICKS);
            if (action->ticks == BANJO_POUND_IMPACT_TICKS) {
                BanjoActions_SetPose(action, input->hitCeiling ? BANJO_ACTION_POUND_LAND : BANJO_ACTION_POUND_REBOUND);
                return input->hitCeiling ? BANJO_COMMAND_NONE : BANJO_COMMAND_POUND_REBOUND;
            }
        }
        return BANJO_COMMAND_NONE;
    }
    if (action->pose == BANJO_ACTION_POUND_REBOUND && (input->canAct || input->canLand)) {
        BanjoActions_SetPose(action, BANJO_ACTION_POUND_LAND);
        return BANJO_COMMAND_NONE;
    }
    if (action->pose == BANJO_ACTION_POUND_LAND && !input->contextPressed && !input->jumpPressed) {
        action->ticks = BanjoActions_Advance(action->ticks, tickUnits, BANJO_POUND_LAND_TICKS);
        if (action->ticks < BANJO_POUND_LAND_TICKS) {
            return BANJO_COMMAND_NONE;
        }
    }
    if (!input->canAct) {
        BanjoActions_SetPose(action, BANJO_ACTION_NONE);
        return BANJO_COMMAND_NONE;
    }
    if (BanjoActions_IsEgg(action->pose)) {
        const unsigned previous = action->ticks;
        const bool forward = action->pose == BANJO_ACTION_EGG_FORWARD;
        action->ticks = BanjoActions_Advance(previous, tickUnits, BANJO_EGG_TOTAL_TICKS);
        const bool release = previous < BANJO_EGG_RELEASE_TICKS && action->ticks >= BANJO_EGG_RELEASE_TICKS;
        if (action->ticks == BANJO_EGG_TOTAL_TICKS) {
            BanjoActions_SetPose(action, input->crouchHeld ? BANJO_ACTION_CROUCH : BANJO_ACTION_NONE);
            action->ticks = input->crouchHeld ? BANJO_CROUCH_TICKS : 0;
        }
        if (release) {
            return forward ? BANJO_COMMAND_FORWARD_EGG : BANJO_COMMAND_REAR_EGG;
        }
        return BANJO_COMMAND_NONE;
    }
    if (action->pose == BANJO_ACTION_FLIP_ENTER && action->ticks < BANJO_FLIP_LAUNCH_TICKS) {
        if (!input->flipAllowed) {
            BanjoActions_SetPose(action, BANJO_ACTION_NONE);
            return BANJO_COMMAND_NONE;
        }
        action->ticks += tickUnits;
        return action->ticks >= BANJO_FLIP_LAUNCH_TICKS ? BANJO_COMMAND_FLIP : BANJO_COMMAND_NONE;
    }
    if (input->crouchHeld) {
        if (input->jumpPressed && input->flipAllowed) {
            BanjoActions_SetPose(action, BANJO_ACTION_FLIP_ENTER);
        } else if (input->forwardEggPressed) {
            BanjoActions_SetPose(action, BANJO_ACTION_EGG_FORWARD);
        } else if (input->attackPressed) {
            BanjoActions_SetPose(action, BANJO_ACTION_EGG);
        } else {
            const unsigned previous = action->pose == BANJO_ACTION_CROUCH ? action->ticks : 0;
            action->pose = BANJO_ACTION_CROUCH;
            action->ticks = BanjoActions_Advance(previous, tickUnits, BANJO_CROUCH_TICKS);
        }
        return BANJO_COMMAND_NONE;
    }
    if (input->jumpPressed) {
        BanjoActions_SetPose(action, input->flightModifier ? BANJO_ACTION_FLIGHT : BANJO_ACTION_JUMP);
        return BANJO_COMMAND_JUMP;
    }
    BanjoActions_SetPose(action, input->attackPressed ? BANJO_ACTION_ROLL : BANJO_ACTION_NONE);
    return input->attackPressed ? BANJO_COMMAND_ROLL : BANJO_COMMAND_NONE;
}

// BS_10_BFLAP deploys first, then resets vertical speed when Kazooie's wings open.
static inline void BanjoActions_StepFlap(BanjoActionState* action, const BanjoActionInput* input, unsigned ticks) {
    static const float periods[] = { 0.15f, 0.20f, 0.27f, 0.38f, 0.40f, 0.70f };
    const unsigned previousTicks = action->ticks;
    action->ticks = BanjoActions_Advance(previousTicks, ticks, BANJO_FLAP_TICKS);
    if (action->ticks == BANJO_FLAP_TICKS) {
        BanjoActions_SetPose(action, BANJO_ACTION_NONE);
        return;
    }
    if (action->pose == BANJO_ACTION_FLAP_ENTER) {
        if (action->ticks >= BANJO_FLAP_DEPLOY_TICKS) {
            action->pose = BANJO_ACTION_FLAP;
        }
        return;
    }
    const float previous = action->wingPhase;
    const float period = action->wingsReleased ? 1.0f : periods[action->wingCycles < 5 ? action->wingCycles : 5];
    action->wingPhase = fmodf(previous + ticks / (60.0f * period), 1.0f);
    if (BanjoActions_Crossed(previous, action->wingPhase, 0.9f)) {
        action->wingCycles++;
    }
    if (!input->jumpHeld && previousTicks >= 41) { // The release stage follows the 0.67-second transition.
        action->wingsReleased = true;
    }
}

static inline void BanjoActions_StepFlipAir(BanjoActionState* action, bool holdA, unsigned ticks) {
    if (action->pose == BANJO_ACTION_FLIP_ENTER) {
        action->ticks += ticks;
        if (BanjoActions_FlipEntryPhase(action->ticks) >= BANJO_FLIP_HOLD_PHASE) {
            BanjoActions_SetPose(action, BANJO_ACTION_FLIP_HOLD);
            action->wingPhase = 0.0f;
        }
    } else if (action->pose == BANJO_ACTION_FLIP_HOLD) {
        if (holdA) {
            action->wingPhase = fmodf(action->wingPhase + ticks / (60.0f * 0.13f), 1.0f);
        } else {
            BanjoActions_SetPose(action, BANJO_ACTION_FLIP_EXIT);
        }
    } else {
        action->ticks = BanjoActions_Advance(action->ticks, ticks, 48);
    }
}

static inline void BanjoActions_StepAir(BanjoActionState* action, const BanjoActionInput* input, unsigned tickUnits) {
    if (!input->canAct) {
        BanjoActions_SetPose(action, BANJO_ACTION_NONE);
        return;
    }
    if (action->pose == BANJO_ACTION_POUND) {
        action->ticks = BanjoActions_Advance(action->ticks, tickUnits, BANJO_POUND_POSE_TICKS);
        return;
    }
    if (action->pose == BANJO_ACTION_POUND_REBOUND) {
        action->ticks = BanjoActions_Advance(action->ticks, tickUnits, BANJO_POUND_REBOUND_TICKS);
        return;
    }
    if (action->pose == BANJO_ACTION_POUND_IMPACT) {
        BanjoActions_SetPose(action, BANJO_ACTION_NONE);
        return;
    }
    if (input->poundPressed) {
        BanjoActions_SetPose(action, BANJO_ACTION_POUND);
        return;
    }
    if (BanjoActions_IsFlip(action->pose)) {
        if (BanjoActions_IsFlipLanding(action->pose) ||
            (action->pose == BANJO_ACTION_FLIP_ENTER && action->ticks < BANJO_FLIP_LAUNCH_TICKS)) {
            BanjoActions_SetPose(action, BANJO_ACTION_NONE);
        } else {
            BanjoActions_StepFlipAir(action, input->jumpHeld, tickUnits);
        }
        return;
    }
    if (BanjoActions_IsFlying(action->pose)) {
        if (action->pose == BANJO_ACTION_DART) {
            action->ticks = BanjoActions_Advance(action->ticks, tickUnits, BANJO_DART_TICKS);
            if (input->hitWall || input->hitCeiling || action->ticks == BANJO_DART_TICKS) {
                BanjoActions_SetPose(action, BANJO_ACTION_FLIGHT);
                action->wingPhase = 0.0f;
                action->flightDartCooldown = BANJO_FLIGHT_DART_COOLDOWN_TICKS;
            }
        } else {
            const unsigned cooldown = action->flightDartCooldown;
            action->flightDartCooldown = cooldown - BanjoActions_Advance(0, tickUnits, cooldown);
            const unsigned boost = action->flightBoostTicks;
            action->flightBoostTicks = boost - BanjoActions_Advance(0, tickUnits, boost);
            if (input->flapPressed && !input->hitCeiling && BanjoActions_FlightBoostReady(action)) {
                action->flightBoostTicks = BANJO_FLIGHT_BOOST_TICKS;
                action->wingPhase = 0.0f;
            }
            if (input->attackPressed && !input->hitWall && !input->hitCeiling && action->flightDartCooldown == 0 &&
                !action->flightLaunching) {
                BanjoActions_SetPose(action, BANJO_ACTION_DART);
                action->flightBoostTicks = 0;
            } else {
                const float period = action->flightBoostTicks > 0 ? 0.30f : 0.62f;
                action->wingPhase = fmodf(action->wingPhase + tickUnits / (60.0f * period), 1.0f);
            }
        }
        return;
    }
    if (input->flightPressed) {
        BanjoActions_SetPose(action, BANJO_ACTION_FLIGHT);
        return;
    }
    if (BanjoActions_IsFlap(action->pose)) {
        BanjoActions_StepFlap(action, input, tickUnits);
        return;
    }
    if (input->jumpPressed && !action->flapUsed) {
        BanjoActions_SetPose(action, BANJO_ACTION_FLAP_ENTER);
        action->flapUsed = true;
        return;
    }
    if (action->pose != BANJO_ACTION_JUMP) {
        BanjoActions_SetPose(action, BANJO_ACTION_NONE);
    }
}

#endif
