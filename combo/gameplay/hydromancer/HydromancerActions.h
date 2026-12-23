#ifndef COMBO_HYDROMANCER_ACTIONS_H
#define COMBO_HYDROMANCER_ACTIONS_H

/* Engine-independent controls, measured in simulation updates, not render frames. */
#define HYDROMANCER_ALTERNATIVE_CVAR "gEnhancements.SkijerNEI.AlternativeSW97Spells"
#define HYDRO_ENTRY_COST 4
#define HYDRO_GATHER_TICKS 12
#define HYDRO_HOLD_TICKS 6
#define HYDRO_BOLT 1
#define HYDRO_TORRENT 2
#define HYDRO_BARRIER 4
#define HYDRO_WAVE 8

typedef struct HydroActions {
    unsigned char gathering, held, cooldown, waveCooldown, barrierClock, torrentClock;
    unsigned char armed, consumed, hand, pose, poseTicks, rBlocked;
} HydroActions;

static inline void HydroActions_Enter(HydroActions* a) {
    *a = (HydroActions){ 0 };
    a->gathering = HYDRO_GATHER_TICKS;
}
static inline void HydroActions_CancelInput(HydroActions* a) {
    a->armed = a->held = a->consumed = a->barrierClock = a->torrentClock = a->pose = a->poseTicks = 0;
    a->rBlocked = 1;
}
static inline unsigned HydroActions_Tick(HydroActions* a, int allowed, int firstPerson, int b, int bPress, int r) {
    unsigned events = 0;
    if (!allowed) {
        HydroActions_CancelInput(a);
        a->rBlocked = !!r;
        return 0;
    }
    /* A shield held across a native input interruption is not a new cast. */
    if (!r)
        a->rBlocked = 0;
    r = r && !a->rBlocked;
    if (a->cooldown)
        --a->cooldown;
    if (a->waveCooldown)
        --a->waveCooldown;
    if (a->poseTicks && !--a->poseTicks)
        a->pose = 0;
    if (a->gathering) {
        --a->gathering;
        return 0;
    }
    /* A fresh B press is required after activation, pause, cutscene, or combo. */
    if (bPress && b) {
        a->armed = 1;
        a->held = a->consumed = a->torrentClock = 0;
    }
    if (r && !firstPerson) {
        if (b && a->armed) {
            if (!a->consumed && !a->waveCooldown) {
                events |= HYDRO_WAVE;
                a->waveCooldown = 24;
                a->pose = HYDRO_WAVE;
                a->poseTicks = 8;
            }
            a->consumed = 1;
        }
        if (!a->barrierClock)
            events |= HYDRO_BARRIER;
        a->barrierClock = (a->barrierClock + 1) % 8;
        if (!(events & HYDRO_WAVE)) {
            a->pose = HYDRO_BARRIER;
            a->poseTicks = 2;
        }
    } else {
        a->barrierClock = 0;
        if (a->armed && !a->consumed && b) {
            if (a->held < 255)
                ++a->held;
            if (a->held >= HYDRO_HOLD_TICKS) {
                if (!a->torrentClock)
                    events |= HYDRO_TORRENT;
                a->torrentClock = (a->torrentClock + 1) % 5;
                a->pose = HYDRO_TORRENT;
                a->poseTicks = 2;
            }
        }
    }
    if (!b && a->armed) {
        if (!a->consumed && a->held && a->held < HYDRO_HOLD_TICKS && !a->cooldown) {
            events |= HYDRO_BOLT;
            a->cooldown = 5;
            a->hand ^= 1;
            a->pose = HYDRO_BOLT;
            a->poseTicks = 5;
        }
        a->armed = a->held = a->consumed = a->torrentClock = 0;
    }
    return events;
}
#endif
