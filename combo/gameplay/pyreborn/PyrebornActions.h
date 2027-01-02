#ifndef COMBO_PYREBORN_ACTIONS_H
#define COMBO_PYREBORN_ACTIONS_H

/* Native simulation cadence (20 Hz). No automatic repeat while held. */
enum {
    PYREBORN_ENTRY_COST = 4,
    PYREBORN_ACTIVATE_TICKS = 33,
    PYREBORN_CHARGE_START = 5,
    PYREBORN_CHARGE_READY = 22,
    PYREBORN_LASH_TICKS = 34,
    PYREBORN_LASH_HIT = 11,
    PYREBORN_ERUPTION_TICKS = 20,
    PYREBORN_ERUPTION_HIT = 5,
    PYREBORN_R_HOLD = 8,
    PYREBORN_WALL_READY = 16,
    PYREBORN_WALL_TICKS = 27,
    PYREBORN_WALL_HIT = 5,
    PYREBORN_CINDER_EMIT = 60,
    PYREBORN_CINDER_LIFE = 55,
    PYREBORN_CINDER_SPACING = 12,
    PYREBORN_FIRE_PULSE = 12,
    PYREBORN_FIREWALL_LIFE = 65,
    PYREBORN_CINDER_COOLDOWN = 84,
    PYREBORN_WALL_COOLDOWN = 76,
    PYREBORN_CINDER_MAX = 20,
    PYREBORN_WALL_MAX = 7
};
enum PyrebornPhase {
    PYREBORN_IDLE,
    PYREBORN_ACTIVATE,
    PYREBORN_B_PENDING,
    PYREBORN_LASH,
    PYREBORN_ERUPTION,
    PYREBORN_R_PENDING,
    PYREBORN_FIREWALL
};
enum PyrebornEvent {
    PYREBORN_NONE,
    PYREBORN_LASH_START,
    PYREBORN_LASH_STRIKE,
    PYREBORN_ERUPTION_START,
    PYREBORN_ERUPTION_STRIKE,
    PYREBORN_CINDER_START,
    PYREBORN_WALL_START,
    PYREBORN_WALL_PLACE
};
typedef struct {
    unsigned char phase, ticks, cinderEmit, cinderCooldown, wallCooldown;
} PyrebornActions;
static inline void PyrebornActions_Cancel(PyrebornActions* a) {
    a->phase = PYREBORN_IDLE;
    a->ticks = a->cinderEmit = 0;
}
static inline void PyrebornActions_Enter(PyrebornActions* a) {
    a->phase = PYREBORN_ACTIVATE;
    a->ticks = a->cinderEmit = a->cinderCooldown = a->wallCooldown = 0;
}
static inline unsigned PyrebornActions_Tick(PyrebornActions* a, int allowed, int b, int bp, int br, int r, int rp,
                                            int rr) {
    if (a->cinderEmit)
        --a->cinderEmit;
    if (a->cinderCooldown)
        --a->cinderCooldown;
    if (a->wallCooldown)
        --a->wallCooldown;
    if (!allowed) {
        PyrebornActions_Cancel(a);
        return PYREBORN_NONE;
    }
    switch (a->phase) {
        case PYREBORN_ACTIVATE:
            if (++a->ticks >= PYREBORN_ACTIVATE_TICKS)
                PyrebornActions_Cancel(a);
            break;
        case PYREBORN_B_PENDING:
            if (b && !r) {
                if (a->ticks < PYREBORN_CHARGE_READY)
                    ++a->ticks;
            } else if (br && !r) {
                int charged = a->ticks >= PYREBORN_CHARGE_READY;
                a->phase = charged ? PYREBORN_ERUPTION : PYREBORN_LASH;
                a->ticks = 0;
                return charged ? PYREBORN_ERUPTION_START : PYREBORN_LASH_START;
            } else {
                a->phase = PYREBORN_IDLE;
                a->ticks = 0;
            }
            break;
        case PYREBORN_LASH:
            if (++a->ticks == PYREBORN_LASH_HIT)
                return PYREBORN_LASH_STRIKE;
            if (a->ticks >= PYREBORN_LASH_TICKS) {
                a->phase = PYREBORN_IDLE;
                a->ticks = 0;
            }
            break;
        case PYREBORN_ERUPTION:
            if (++a->ticks == PYREBORN_ERUPTION_HIT)
                return PYREBORN_ERUPTION_STRIKE;
            if (a->ticks >= PYREBORN_ERUPTION_TICKS) {
                a->phase = PYREBORN_IDLE;
                a->ticks = 0;
            }
            break;
        case PYREBORN_R_PENDING:
            if (r && !b) {
                if (a->ticks < PYREBORN_WALL_READY)
                    ++a->ticks;
            } else {
                int count = a->ticks;
                a->phase = PYREBORN_IDLE;
                a->ticks = 0;
                if (rr && !b) {
                    if (count < PYREBORN_R_HOLD && !a->cinderCooldown) {
                        a->cinderEmit = PYREBORN_CINDER_EMIT;
                        a->cinderCooldown = PYREBORN_CINDER_COOLDOWN;
                        return PYREBORN_CINDER_START;
                    } else if (count >= PYREBORN_R_HOLD && !a->wallCooldown) {
                        a->phase = PYREBORN_FIREWALL;
                        a->wallCooldown = PYREBORN_WALL_COOLDOWN;
                        return PYREBORN_WALL_START;
                    }
                }
            }
            break;
        case PYREBORN_FIREWALL:
            if (++a->ticks == PYREBORN_WALL_HIT)
                return PYREBORN_WALL_PLACE;
            if (a->ticks >= PYREBORN_WALL_TICKS) {
                a->phase = PYREBORN_IDLE;
                a->ticks = 0;
            }
            break;
        default:
            if (bp && b && !r) {
                a->phase = PYREBORN_B_PENDING;
                a->ticks = 1;
            } else if (rp && r && !b) {
                a->phase = PYREBORN_R_PENDING;
                a->ticks = 1;
            }
            break;
    }
    return PYREBORN_NONE;
}
static inline int PyrebornStrikeAllowed(int registered, unsigned frame, unsigned now, int owner, int room, int exact,
                                        int hostile) {
    return registered && now - frame == 1u && owner && room && exact && hostile;
}
static inline int PyrebornPlacementAllowed(int owner, int sameRoom, int ground, int dry, int doorClear, int lineClear) {
    return owner && sameRoom && ground && dry && doorClear && lineClear;
}
static inline unsigned PyrebornFireAge(unsigned life) {
    return life ? life - 1 : 0;
}
static inline int PyrebornFirePulse(unsigned ticks) {
    return ticks % PYREBORN_FIRE_PULSE == 0;
}
#endif
