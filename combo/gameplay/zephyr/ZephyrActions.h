#ifndef COMBO_ZEPHYR_ACTIONS_H
#define COMBO_ZEPHYR_ACTIONS_H
/* At native 20-Hz simulation cadence; never advance gameplay from draw. */
enum {
    ZEPHYR_ENTRY_COST = 4,
    ZEPHYR_ACTIVATE_TICKS = 28,
    ZEPHYR_VAULT_HOLD_TICKS = 12,
    ZEPHYR_DASH_TICKS = 11,
    ZEPHYR_VORTEX_CHARGE_TICKS = 26,
    ZEPHYR_VORTEX_TICKS = 24,
    ZEPHYR_ATTACK_RECOVERY = 10,
};
enum ZephyrPhase {
    ZEPHYR_IDLE,
    ZEPHYR_ACTIVATE,
    ZEPHYR_VAULT_GATHER,
    ZEPHYR_DASH,
    ZEPHYR_GLIDE,
    ZEPHYR_ATTACK_CHARGE,
    ZEPHYR_SWEEP,
    ZEPHYR_VORTEX,
    ZEPHYR_RECOVERY
};
enum ZephyrEvent { ZEPHYR_NONE, ZEPHYR_VAULT_EVENT, ZEPHYR_DASH_EVENT, ZEPHYR_SWEEP_EVENT, ZEPHYR_VORTEX_EVENT };
typedef struct ZephyrActions {
    unsigned char phase, ticks, dashSpent;
} ZephyrActions;
static inline void ZephyrActions_Cancel(ZephyrActions* a) {
    a->phase = ZEPHYR_IDLE;
    a->ticks = 0;
}
static inline void ZephyrActions_Enter(ZephyrActions* a, int grounded) {
    a->phase = ZEPHYR_ACTIVATE;
    a->ticks = 0;
    /* Midair reactivation cannot replenish a dash spent before toggling. */
    a->dashSpent = !grounded;
}
static inline void ZephyrActions_Recover(ZephyrActions* a) {
    a->phase = ZEPHYR_RECOVERY;
    a->ticks = 0;
}
static inline unsigned ZephyrActions_Tick(ZephyrActions* a, int allowed, int grounded, int aerial, int canVault, int r,
                                          int rPress, int rRelease, int glide, int b, int bPress, int bRelease) {
    if (grounded)
        a->dashSpent = 0;
    if (!allowed) {
        ZephyrActions_Cancel(a);
        return ZEPHYR_NONE;
    }
    switch (a->phase) {
        case ZEPHYR_ACTIVATE:
            if (++a->ticks >= ZEPHYR_ACTIVATE_TICKS)
                ZephyrActions_Cancel(a);
            return ZEPHYR_NONE;
        case ZEPHYR_SWEEP:
            if (++a->ticks >= ZEPHYR_ATTACK_RECOVERY)
                ZephyrActions_Cancel(a);
            return ZEPHYR_NONE;
        case ZEPHYR_VORTEX:
            if (++a->ticks >= ZEPHYR_VORTEX_TICKS)
                ZephyrActions_Recover(a);
            return ZEPHYR_NONE;
        case ZEPHYR_RECOVERY:
            if (++a->ticks >= ZEPHYR_ATTACK_RECOVERY)
                ZephyrActions_Cancel(a);
            return ZEPHYR_NONE;
        case ZEPHYR_DASH:
            if (grounded || !aerial)
                ZephyrActions_Cancel(a);
            else if (++a->ticks >= ZEPHYR_DASH_TICKS) {
                a->phase = glide ? ZEPHYR_GLIDE : ZEPHYR_IDLE;
                a->ticks = 0;
            }
            return ZEPHYR_NONE;
        case ZEPHYR_VAULT_GATHER:
            if (!grounded || !canVault) {
                ZephyrActions_Cancel(a);
                return ZEPHYR_NONE;
            }
            if (r) {
                if (a->ticks < ZEPHYR_VAULT_HOLD_TICKS)
                    ++a->ticks;
            } else {
                int full = a->ticks >= ZEPHYR_VAULT_HOLD_TICKS;
                ZephyrActions_Cancel(a);
                if (full && rRelease)
                    return ZEPHYR_VAULT_EVENT;
            }
            return ZEPHYR_NONE;
        case ZEPHYR_ATTACK_CHARGE:
            if (!grounded) {
                ZephyrActions_Cancel(a);
                return ZEPHYR_NONE;
            }
            if (r && rPress && canVault) {
                a->phase = ZEPHYR_VAULT_GATHER;
                a->ticks = 1;
                return ZEPHYR_NONE;
            }
            if (b && !r) {
                if (a->ticks < ZEPHYR_VORTEX_CHARGE_TICKS)
                    ++a->ticks;
            } else {
                int full = a->ticks >= ZEPHYR_VORTEX_CHARGE_TICKS;
                if (bRelease && !r) {
                    a->phase = full ? ZEPHYR_VORTEX : ZEPHYR_SWEEP;
                    a->ticks = 0;
                    return full ? ZEPHYR_VORTEX_EVENT : ZEPHYR_SWEEP_EVENT;
                }
                ZephyrActions_Cancel(a);
            }
            return ZEPHYR_NONE;
        default:
            break;
    }
    if (aerial && !grounded) {
        if (r && rPress && !a->dashSpent) {
            a->dashSpent = 1;
            a->phase = ZEPHYR_DASH;
            a->ticks = 0;
            return ZEPHYR_DASH_EVENT;
        }
        if (glide) {
            a->phase = ZEPHYR_GLIDE;
            a->ticks = 0;
        } else
            ZephyrActions_Cancel(a);
    } else {
        ZephyrActions_Cancel(a);
        if (grounded && canVault) {
            if (r && rPress) {
                a->phase = ZEPHYR_VAULT_GATHER;
                a->ticks = 1;
            } else if (b && bPress && !r) {
                a->phase = ZEPHYR_ATTACK_CHARGE;
                a->ticks = 1;
            }
        }
    }
    return ZEPHYR_NONE;
}
static inline int ZephyrEnemyAllowed(int currentRoom, int live, int enemy, int hostile, int attention,
                                     int friendlyOrInteractive, int movable, int hasHealth, int unownedSoul) {
    return currentRoom && live && enemy && hostile && attention && !friendlyOrInteractive && movable && hasHealth &&
           !unownedSoul;
}
/* Both hosts consume AT registrations on the immediately following
 * gameplay tick before running player input/update again. */
static inline int ZephyrStrikeFrameAllowed(unsigned registeredFrame, unsigned collisionFrame) {
    return collisionFrame - registeredFrame == 1u;
}
static inline int ZephyrStrikeTargetAllowed(int registered, int expectedFrame, int sameRoom, int liveOwner,
                                            int intended, int eligible) {
    return registered && expectedFrame && sameRoom && liveOwner && intended && eligible;
}
#endif
