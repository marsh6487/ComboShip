#ifndef COMBO_BANJO_ACTIONS_H
#define COMBO_BANJO_ACTIONS_H

#include "BanjoMask.h"

// Times are in 60 Hz units. The render clock never advances gameplay.
enum {
    BANJO_CROUCH_TICKS = 8,
    BANJO_EGG_RELEASE_TICKS = 14,
    BANJO_EGG_TOTAL_TICKS = 28,
    BANJO_FLAP_TICKS = 40,
    BANJO_FLIGHT_CYCLE_TICKS = 32,
    BANJO_DART_TICKS = 18,
    BANJO_POUND_WINDUP_TICKS = 6,
    BANJO_POUND_POSE_TICKS = 18,
    BANJO_POUND_LAND_TICKS = 15,
};

typedef struct {
    BanjoActionPose pose;
    unsigned ticks;
    bool flapUsed;
} BanjoActionState;

typedef struct {
    bool canAct;
    bool canLand;
    bool contextPressed;
    bool crouchHeld;
    bool flightHeld;
    bool flightPressed;
    bool jumpPressed;
    bool attackPressed;
    bool poundPressed;
    bool forwardEggPressed;
    bool hitWall;
} BanjoActionInput;

typedef enum {
    BANJO_COMMAND_NONE,
    BANJO_COMMAND_ROLL,
    BANJO_COMMAND_JUMP,
    BANJO_COMMAND_REAR_EGG,
    BANJO_COMMAND_FORWARD_EGG,
    BANJO_COMMAND_POUND_IMPACT,
} BanjoCommand;

static inline bool BanjoActions_IsEgg(BanjoActionPose pose) {
    return pose == BANJO_ACTION_EGG || pose == BANJO_ACTION_EGG_FORWARD;
}

static inline bool BanjoActions_IsFlying(BanjoActionPose pose) {
    return pose == BANJO_ACTION_FLIGHT || pose == BANJO_ACTION_DART;
}

static inline bool BanjoActions_IsAerial(BanjoActionPose pose) {
    return BanjoActions_IsFlying(pose) || pose == BANJO_ACTION_FLAP || pose == BANJO_ACTION_POUND;
}

static inline unsigned BanjoActions_Advance(unsigned elapsed, unsigned step, unsigned limit) {
    return elapsed >= limit || step >= limit - elapsed ? limit : elapsed + step;
}

static inline void BanjoActions_SetPose(BanjoActionState* action, BanjoActionPose pose) {
    action->pose = pose;
    action->ticks = 0;
}

static inline float BanjoActions_Phase(const BanjoActionState* action) {
    switch (action->pose) {
        case BANJO_ACTION_CROUCH:
            return (float)action->ticks / BANJO_CROUCH_TICKS;
        case BANJO_ACTION_EGG:
        case BANJO_ACTION_EGG_FORWARD:
            return (float)action->ticks / BANJO_EGG_TOTAL_TICKS;
        case BANJO_ACTION_FLAP:
            return (float)action->ticks / BANJO_FLAP_TICKS;
        case BANJO_ACTION_FLIGHT:
            return (float)action->ticks / BANJO_FLIGHT_CYCLE_TICKS;
        case BANJO_ACTION_DART:
            return (float)action->ticks / BANJO_DART_TICKS;
        case BANJO_ACTION_POUND:
            return (float)action->ticks / BANJO_POUND_POSE_TICKS;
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
        BanjoActions_SetPose(action, BANJO_ACTION_POUND_LAND);
        return BANJO_COMMAND_POUND_IMPACT;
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
    if (input->crouchHeld) {
        if (input->forwardEggPressed) {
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
        BanjoActions_SetPose(action, input->flightHeld ? BANJO_ACTION_FLIGHT : BANJO_ACTION_NONE);
        return BANJO_COMMAND_JUMP;
    }
    BanjoActions_SetPose(action, BANJO_ACTION_NONE);
    return input->attackPressed ? BANJO_COMMAND_ROLL : BANJO_COMMAND_NONE;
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
    if (input->poundPressed) {
        BanjoActions_SetPose(action, BANJO_ACTION_POUND);
        return;
    }
    if (BanjoActions_IsFlying(action->pose)) {
        if (!input->flightHeld) {
            BanjoActions_SetPose(action, BANJO_ACTION_NONE);
        } else if (action->pose == BANJO_ACTION_DART) {
            action->ticks = BanjoActions_Advance(action->ticks, tickUnits, BANJO_DART_TICKS);
            if (input->hitWall || action->ticks == BANJO_DART_TICKS) {
                BanjoActions_SetPose(action, BANJO_ACTION_FLIGHT);
            }
        } else if (input->attackPressed && !input->hitWall) {
            BanjoActions_SetPose(action, BANJO_ACTION_DART);
        } else {
            action->ticks = (action->ticks + tickUnits % BANJO_FLIGHT_CYCLE_TICKS) % BANJO_FLIGHT_CYCLE_TICKS;
        }
        return;
    }
    if (input->flightPressed) {
        BanjoActions_SetPose(action, BANJO_ACTION_FLIGHT);
        return;
    }
    if (action->pose == BANJO_ACTION_FLAP) {
        action->ticks = BanjoActions_Advance(action->ticks, tickUnits, BANJO_FLAP_TICKS);
        if (action->ticks == BANJO_FLAP_TICKS) {
            BanjoActions_SetPose(action, BANJO_ACTION_NONE);
        }
        return;
    }
    if (input->jumpPressed && !action->flapUsed) {
        BanjoActions_SetPose(action, BANJO_ACTION_FLAP);
        action->flapUsed = true;
        return;
    }
    BanjoActions_SetPose(action, BANJO_ACTION_NONE);
}

#endif
