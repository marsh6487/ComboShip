#ifndef COMBO_LUMINARY_ACTIONS_H
#define COMBO_LUMINARY_ACTIONS_H

/* Simulation ticks (20 Hz in both native gameplay hosts), never render time. */
enum {
    LUMINARY_ENTRY_COST = 4,
    LUMINARY_ACTIVATE_TICKS = 12,
    LUMINARY_GATHER_TICKS = 12,
    LUMINARY_CONDENSE_TICKS = 18,
    LUMINARY_CHARGE_TICKS = LUMINARY_GATHER_TICKS + LUMINARY_CONDENSE_TICKS,
    LUMINARY_DISCHARGE_TICKS = 5,
    LUMINARY_RECOVERY_TICKS = 10,
};
enum LuminaryPhase {
    LUMINARY_IDLE,
    LUMINARY_ACTIVATE,
    LUMINARY_GATHER,
    LUMINARY_CONDENSE,
    LUMINARY_CHARGED,
    LUMINARY_DISCHARGE,
    LUMINARY_RECOVER,
    LUMINARY_AIM,
    LUMINARY_FLIGHT
};
enum LuminaryEvent { LUMINARY_NO_EVENT, LUMINARY_FIRE, LUMINARY_SEND_ANCHOR };

typedef struct LuminaryActions {
    unsigned char phase, ticks;
} LuminaryActions;

static inline void LuminaryActions_Enter(LuminaryActions* a) {
    a->phase = LUMINARY_ACTIVATE;
    a->ticks = 0;
}
static inline void LuminaryActions_Cancel(LuminaryActions* a) {
    a->phase = LUMINARY_IDLE;
    a->ticks = 0;
}
static inline void LuminaryActions_FinishAnchor(LuminaryActions* a) {
    a->phase = LUMINARY_RECOVER;
    a->ticks = 0;
}
static inline int LuminaryActions_IsCharging(const LuminaryActions* a) {
    return a->phase == LUMINARY_GATHER || a->phase == LUMINARY_CONDENSE || a->phase == LUMINARY_CHARGED;
}
static inline unsigned LuminaryActions_Tick(LuminaryActions* a, int allowed, int firstPerson, int b, int bPress, int r,
                                            int rPress) {
    if (!allowed) {
        LuminaryActions_Cancel(a);
        return LUMINARY_NO_EVENT;
    }
    switch (a->phase) {
        case LUMINARY_ACTIVATE:
            if (++a->ticks >= LUMINARY_ACTIVATE_TICKS)
                LuminaryActions_Cancel(a);
            break;
        case LUMINARY_DISCHARGE:
            if (++a->ticks >= LUMINARY_DISCHARGE_TICKS)
                LuminaryActions_FinishAnchor(a);
            break;
        case LUMINARY_RECOVER:
            if (++a->ticks >= LUMINARY_RECOVERY_TICKS)
                LuminaryActions_Cancel(a);
            break;
        case LUMINARY_FLIGHT:
            /* Flight owns the action until native collision validation completes. */
            if (firstPerson)
                LuminaryActions_Cancel(a);
            break;
        case LUMINARY_AIM:
            if (firstPerson)
                LuminaryActions_Cancel(a);
            else if (!r) {
                a->phase = LUMINARY_FLIGHT;
                a->ticks = 0;
                return LUMINARY_SEND_ANCHOR;
            } else if (a->ticks < 10)
                ++a->ticks;
            break;
        case LUMINARY_GATHER:
        case LUMINARY_CONDENSE:
        case LUMINARY_CHARGED:
            if (r && !firstPerson) {
                LuminaryActions_Cancel(a);
                if (rPress)
                    a->phase = LUMINARY_AIM;
            } else if (!b) {
                if (a->phase == LUMINARY_CHARGED) {
                    a->phase = LUMINARY_DISCHARGE;
                    a->ticks = 0;
                    return LUMINARY_FIRE;
                }
                LuminaryActions_Cancel(a); /* Early release never fires. */
            } else {
                if (a->ticks < LUMINARY_CHARGE_TICKS)
                    ++a->ticks;
                a->phase = a->ticks >= LUMINARY_CHARGE_TICKS   ? LUMINARY_CHARGED
                           : a->ticks >= LUMINARY_GATHER_TICKS ? LUMINARY_CONDENSE
                                                               : LUMINARY_GATHER;
            }
            break;
        default:
            if (r && !firstPerson) {
                if (rPress) {
                    a->phase = LUMINARY_AIM;
                    a->ticks = 0;
                }
            } else if (b && bPress) {
                a->phase = LUMINARY_GATHER;
                a->ticks = 1;
            }
            break;
    }
    return LUMINARY_NO_EVENT;
}

/* Fail closed on a missing or unsafe part of a landing check. This predicate
 * is shared by the preview, launch and impact validation. */
static inline int LuminaryLandingAllowed(int sameRoom, int staticFloor, int levelFloor, int safeSurface, int dry,
                                         int clearance, int clearPath, int destinationFree, int inRange) {
    return sameRoom && staticFloor && levelFloor && safeSurface && dry && clearance && clearPath && destinationFree &&
           inRange;
}
#endif
