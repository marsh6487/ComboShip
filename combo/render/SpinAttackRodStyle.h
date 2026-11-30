#ifndef COMBO_SPIN_ATTACK_ROD_STYLE_H
#define COMBO_SPIN_ATTACK_ROD_STYLE_H

#include "SpinAttackStyle.h"

// Include after the host's player action declarations.
static inline CwSpinStyle CwSpinStyle_FromRodAction(int itemAction) {
    switch (itemAction) {
        case PLAYER_IA_ROD_FIRE:
            return CW_SPIN_STYLE_FIRE;
        case PLAYER_IA_ROD_ICE:
            return CW_SPIN_STYLE_ICE;
        case PLAYER_IA_ROD_LIGHT:
            return CW_SPIN_STYLE_LIGHT;
        default:
            return CW_SPIN_STYLE_NATIVE;
    }
}

#endif
