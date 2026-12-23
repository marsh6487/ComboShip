#ifndef COMBO_SOULWEAVER_ACTIONS_H
#define COMBO_SOULWEAVER_ACTIONS_H

/* Native simulation ticks (20 Hz), independent of draw FPS. */
enum {
    SOUL_ENTRY_COST = 4,
    SOUL_ACTIVATE_TICKS = 30,
    SOUL_CHARGE_TICKS = 24,
    SOUL_PLACE_HOLD_TICKS = 7,
    SOUL_SWAP_TICKS = 20,
    SOUL_SWAP_MIDPOINT = SOUL_SWAP_TICKS / 2,
    SOUL_RECOVERY_TICKS = 12,
};
enum SoulweaverPhase { SOUL_IDLE, SOUL_ACTIVATE, SOUL_CHARGE, SOUL_AIM, SOUL_SWAP, SOUL_RECOVER };
enum SoulweaverEvent {
    SOUL_NO_EVENT,
    SOUL_FIRE,
    SOUL_FIRE_CHARGED,
    SOUL_RECALL,
    SOUL_PLACE,
    SOUL_START_SWAP,
    SOUL_COMMIT_SWAP
};
typedef struct SoulweaverActions {
    unsigned char phase, ticks, alternateHand;
} SoulweaverActions;
static inline void SoulweaverActions_Cancel(SoulweaverActions* a) {
    a->phase = SOUL_IDLE;
    a->ticks = 0;
}
static inline void SoulweaverActions_Enter(SoulweaverActions* a) {
    a->phase = SOUL_ACTIVATE;
    a->ticks = a->alternateHand = 0;
}
static inline void SoulweaverActions_Recover(SoulweaverActions* a) {
    a->phase = SOUL_RECOVER;
    a->ticks = 0;
}
static inline unsigned SoulweaverActions_Tick(SoulweaverActions* a, int allowed, int b, int bPress, int bRelease, int r,
                                              int rPress, int rRelease, int stationed) {
    if (!allowed) {
        SoulweaverActions_Cancel(a);
        return SOUL_NO_EVENT;
    }
    switch (a->phase) {
        case SOUL_ACTIVATE:
            if (++a->ticks >= SOUL_ACTIVATE_TICKS)
                SoulweaverActions_Cancel(a);
            return SOUL_NO_EVENT;
        case SOUL_RECOVER:
            if (++a->ticks >= SOUL_RECOVERY_TICKS)
                SoulweaverActions_Cancel(a);
            return SOUL_NO_EVENT;
        case SOUL_SWAP:
            if (++a->ticks == SOUL_SWAP_MIDPOINT)
                return SOUL_COMMIT_SWAP;
            if (a->ticks >= SOUL_SWAP_TICKS)
                SoulweaverActions_Recover(a);
            return SOUL_NO_EVENT;
        default:
            break;
    }
    /* Pressing B with R held swaps a stationed echo instead of attacking or
     * finalizing a new placement. A missing echo never causes a warp. */
    if (r && bPress && b && stationed) {
        a->phase = SOUL_SWAP;
        a->ticks = 0;
        return SOUL_START_SWAP;
    }
    if (a->phase == SOUL_AIM) {
        if (r) {
            if (a->ticks < SOUL_PLACE_HOLD_TICKS)
                ++a->ticks;
        } else {
            int place = a->ticks >= SOUL_PLACE_HOLD_TICKS;
            SoulweaverActions_Cancel(a);
            if (rRelease)
                return place ? SOUL_PLACE : SOUL_RECALL;
        }
        return SOUL_NO_EVENT;
    }
    if (r && rPress) {
        a->phase = SOUL_AIM;
        a->ticks = 1;
        return SOUL_NO_EVENT;
    }
    if (a->phase == SOUL_CHARGE) {
        if (b && !r) {
            if (a->ticks < SOUL_CHARGE_TICKS)
                ++a->ticks;
        } else {
            int charged = a->ticks >= SOUL_CHARGE_TICKS;
            if (bRelease && !r) {
                SoulweaverActions_Recover(a);
                a->alternateHand ^= 1;
                return charged ? SOUL_FIRE_CHARGED : SOUL_FIRE;
            }
            SoulweaverActions_Cancel(a);
        }
    } else if (b && bPress && !r) {
        a->phase = SOUL_CHARGE;
        a->ticks = 1;
    }
    return SOUL_NO_EVENT;
}
static inline int SoulweaverCanSwap(int stationed, int sameRoom, int validTarget, int stationary, int thirdPerson,
                                    int uninterrupted) {
    return stationed && sameRoom && validTarget && stationary && thirdPerson && uninterrupted;
}

#endif
