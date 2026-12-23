#ifndef COMBO_NIGHTSTALKER_ACTIONS_H
#define COMBO_NIGHTSTALKER_ACTIONS_H

/* Simulation cadence, not draw cadence. Holding never auto-repeats an action. */
enum {
    NIGHTSTALKER_ENTRY_COST = 4,
    NIGHTSTALKER_ACTIVATE_TICKS = 29,
    NIGHTSTALKER_CHARGE_START = 6,
    NIGHTSTALKER_CHARGE_READY = 24,
    NIGHTSTALKER_SLASH_TICKS = 26,
    NIGHTSTALKER_SLASH_HIT = 12,
    NIGHTSTALKER_RUPTURE_TICKS = 13,
    NIGHTSTALKER_RUPTURE_HIT = 6,
    NIGHTSTALKER_R_HOLD = 7,
    NIGHTSTALKER_DASH_TICKS = 19,
    NIGHTSTALKER_DASH_BEGIN = 3,
    NIGHTSTALKER_DASH_END = 11,
    NIGHTSTALKER_VEIL_TICKS = 31,
    NIGHTSTALKER_VEIL_BEGIN = 10,
    NIGHTSTALKER_VEIL_END = 23,
    NIGHTSTALKER_AMBUSH_WARP = 14,
    NIGHTSTALKER_AMBUSH_TICKS = 28,
    NIGHTSTALKER_MOBILITY_COOLDOWN = 34,
    NIGHTSTALKER_VEIL_COOLDOWN = 55
};
enum NightstalkerPhase {
    NIGHTSTALKER_IDLE,
    NIGHTSTALKER_ACTIVATE,
    NIGHTSTALKER_B_PENDING,
    NIGHTSTALKER_SLASH,
    NIGHTSTALKER_RUPTURE,
    NIGHTSTALKER_R_PENDING,
    NIGHTSTALKER_DASH,
    NIGHTSTALKER_VEIL,
    NIGHTSTALKER_AMBUSH
};
enum NightstalkerEvent {
    NIGHTSTALKER_NONE,
    NIGHTSTALKER_CLAW,
    NIGHTSTALKER_BURST,
    NIGHTSTALKER_DASH_START,
    NIGHTSTALKER_VEIL_START,
    NIGHTSTALKER_AMBUSH_START,
    NIGHTSTALKER_AMBUSH_LAND
};
typedef struct NightstalkerActions {
    unsigned char phase, ticks, side, nextSide, mobilityCooldown, veilCooldown;
} NightstalkerActions;

static inline void NightstalkerActions_Cancel(NightstalkerActions* a) {
    a->phase = NIGHTSTALKER_IDLE;
    a->ticks = 0;
}
static inline void NightstalkerActions_Enter(NightstalkerActions* a) {
    a->phase = NIGHTSTALKER_ACTIVATE;
    a->ticks = 0;
    a->side = a->nextSide = a->mobilityCooldown = a->veilCooldown = 0;
}
static inline int NightstalkerDashMoving(const NightstalkerActions* a) {
    return a->phase == NIGHTSTALKER_DASH && a->ticks >= NIGHTSTALKER_DASH_BEGIN && a->ticks < NIGHTSTALKER_DASH_END;
}
static inline int NightstalkerVeilProtects(const NightstalkerActions* a, int held) {
    return held && a->phase == NIGHTSTALKER_VEIL && a->ticks >= NIGHTSTALKER_VEIL_BEGIN &&
           a->ticks < NIGHTSTALKER_VEIL_END;
}
static inline int NightstalkerFullyHidden(const NightstalkerActions* a) {
    return a->phase == NIGHTSTALKER_AMBUSH && a->ticks >= NIGHTSTALKER_AMBUSH_WARP - 1 &&
           a->ticks <= NIGHTSTALKER_AMBUSH_WARP + 1;
}
static inline int NightstalkerBlinking(const NightstalkerActions* a) {
    return (a->phase == NIGHTSTALKER_AMBUSH && a->ticks >= 9 && a->ticks < 22) || NightstalkerDashMoving(a);
}
static inline unsigned NightstalkerActions_Tick(NightstalkerActions* a, int allowed, int b, int bPress, int bRelease,
                                                int r, int rPress, int rRelease, int z) {
    if (a->mobilityCooldown)
        --a->mobilityCooldown;
    if (a->veilCooldown)
        --a->veilCooldown;
    if (!allowed) {
        NightstalkerActions_Cancel(a);
        return NIGHTSTALKER_NONE;
    }
    switch (a->phase) {
        case NIGHTSTALKER_ACTIVATE:
            if (++a->ticks >= NIGHTSTALKER_ACTIVATE_TICKS)
                NightstalkerActions_Cancel(a);
            return NIGHTSTALKER_NONE;
        case NIGHTSTALKER_B_PENDING:
            if (b && !r) {
                if (a->ticks < NIGHTSTALKER_CHARGE_READY)
                    ++a->ticks;
            } else if (bRelease && !r) {
                if (a->ticks >= NIGHTSTALKER_CHARGE_READY)
                    a->phase = NIGHTSTALKER_RUPTURE;
                else {
                    a->phase = NIGHTSTALKER_SLASH;
                    a->side = a->nextSide;
                    a->nextSide ^= 1;
                }
                a->ticks = 0;
            } else
                NightstalkerActions_Cancel(a);
            return NIGHTSTALKER_NONE;
        case NIGHTSTALKER_SLASH:
            if (++a->ticks == NIGHTSTALKER_SLASH_HIT)
                return NIGHTSTALKER_CLAW;
            if (a->ticks >= NIGHTSTALKER_SLASH_TICKS)
                NightstalkerActions_Cancel(a);
            return NIGHTSTALKER_NONE;
        case NIGHTSTALKER_RUPTURE:
            if (++a->ticks == NIGHTSTALKER_RUPTURE_HIT)
                return NIGHTSTALKER_BURST;
            if (a->ticks >= NIGHTSTALKER_RUPTURE_TICKS)
                NightstalkerActions_Cancel(a);
            return NIGHTSTALKER_NONE;
        case NIGHTSTALKER_R_PENDING:
            if (r && !b) {
                if (a->ticks < NIGHTSTALKER_R_HOLD)
                    ++a->ticks;
                if (a->ticks >= NIGHTSTALKER_R_HOLD && !a->veilCooldown) {
                    a->phase = NIGHTSTALKER_VEIL;
                    a->ticks = 0;
                    a->veilCooldown = NIGHTSTALKER_VEIL_COOLDOWN;
                    return NIGHTSTALKER_VEIL_START;
                }
            } else {
                int tap = rRelease && !b && a->ticks < NIGHTSTALKER_R_HOLD && !a->mobilityCooldown;
                NightstalkerActions_Cancel(a);
                if (tap) {
                    a->phase = NIGHTSTALKER_DASH;
                    a->mobilityCooldown = NIGHTSTALKER_MOBILITY_COOLDOWN;
                    return NIGHTSTALKER_DASH_START;
                }
            }
            return NIGHTSTALKER_NONE;
        case NIGHTSTALKER_DASH:
            if (++a->ticks >= NIGHTSTALKER_DASH_TICKS)
                NightstalkerActions_Cancel(a);
            return NIGHTSTALKER_NONE;
        case NIGHTSTALKER_VEIL:
            if (++a->ticks >= NIGHTSTALKER_VEIL_TICKS)
                NightstalkerActions_Cancel(a);
            return NIGHTSTALKER_NONE;
        case NIGHTSTALKER_AMBUSH:
            if (++a->ticks == NIGHTSTALKER_AMBUSH_WARP)
                return NIGHTSTALKER_AMBUSH_LAND;
            if (a->ticks >= NIGHTSTALKER_AMBUSH_TICKS)
                NightstalkerActions_Cancel(a);
            return NIGHTSTALKER_NONE;
        default:
            break;
    }
    if (rPress && r && !b) {
        if (z) {
            if (!a->mobilityCooldown) {
                a->phase = NIGHTSTALKER_AMBUSH;
                a->ticks = 0;
                a->mobilityCooldown = NIGHTSTALKER_MOBILITY_COOLDOWN;
                return NIGHTSTALKER_AMBUSH_START;
            }
        } else {
            a->phase = NIGHTSTALKER_R_PENDING;
            a->ticks = 1;
        }
    } else if (bPress && b && !r) {
        a->phase = NIGHTSTALKER_B_PENDING;
        a->ticks = 1;
    }
    return NIGHTSTALKER_NONE;
}
static inline int NightstalkerStrikeAllowed(int registered, unsigned registeredFrame, unsigned frame, int active,
                                            int sameRoom, int intended, int eligible) {
    return registered && frame - registeredFrame == 1u && active && sameRoom && intended && eligible;
}
/* Both narrow collision exceptions use the same exact actor identity and
 * verified hostile predicate. Never apply to environmental/scripted damage,
 * puzzle actors, NPCs, doors, other players or bosses. */
static inline int NightstalkerPhaseCollisionAllowed(int active, int sameRoom, int phasing, int playerPair,
                                                    int hostile) {
    return !(active && sameRoom && phasing && playerPair && hostile);
}
static inline int NightstalkerAmbushAllowed(int active, int sameRoom, int singleRoom, int target, int clear,
                                            int safeFloor, int free) {
    return active && sameRoom && singleRoom && target && clear && safeFloor && free;
}
#endif
