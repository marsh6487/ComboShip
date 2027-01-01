/* Shared by the two native player TUs, after the six medallion definitions.
 * No new saved fields. The Gerudo style uses the host's existing mode CVar;
 * the cosmetic spell style uses the existing per-file appearance byte. */
#include "combo/gameplay/medallion/FormChoice.h"

static struct {
    PlayState* play;
    Player* player;
    s32 item, kind, decision, scene, room, file;
    u32 addedFlags;
    u8 closing, ready, blockPad;
} sFormChoice;

#ifdef HYDRO_HOST_MM
#define FORM_CHOICE_FREEZE PLAYER_STATE1_20000000
#define FORM_CHOICE_GERUDO_CVAR "gForms.GerudoMoveset"
#else
#define FORM_CHOICE_FREEZE PLAYER_STATE1_IN_CUTSCENE
#define FORM_CHOICE_GERUDO_CVAR "gMods.GerudoMoveset"
#endif

static int FormChoice_Text(PlayState* play) {
#ifdef HYDRO_HOST_MM
    return play->msgCtx.currentTextId;
#else
    return play->msgCtx.textId;
#endif
}

static int FormChoice_IsLive(PlayState* play, Player* p) {
    return play && p && gPlayState == play && p == GET_PLAYER(play) &&
           sFormChoice.play == play && sFormChoice.player == p;
}

int FormChoice_CurrentKind(void) {
    return gPlayState && FormChoice_IsLive(gPlayState, GET_PLAYER(gPlayState)) ? sFormChoice.kind : 0;
}

static void FormChoice_Release(PlayState* play, Player* p, int close) {
    if (FormChoice_IsLive(play, p)) {
        if (close && FormChoice_Text(play) == FORM_CHOICE_TEXT_ID && play->msgCtx.msgMode != MSGMODE_NONE)
            Message_CloseTextbox(play);
        p->stateFlags1 &= ~sFormChoice.addedFlags;
    }
    memset(&sFormChoice, 0, sizeof(sFormChoice));
}

static void FormChoice_StopMotion(Player* p) {
#ifdef HYDRO_HOST_MM
    p->speedXZ = p->actor.speed = 0.0f;
#else
    p->linearVelocity = p->actor.speedXZ = 0.0f;
#endif
    p->actor.velocity.x = p->actor.velocity.z = 0.0f;
    p->yaw = p->actor.shape.rot.y;
}

static void FormChoice_Hold(Player* p) {
    sFormChoice.addedFlags |= FORM_CHOICE_FREEZE & ~p->stateFlags1;
    p->stateFlags1 |= FORM_CHOICE_FREEZE;
    FormChoice_StopMotion(p);
}

static int FormChoice_Kind(s32 item) {
    switch (item) {
        case ITEM_MEDALLION_WATER: return FORM_CHOICE_WATER;
        case ITEM_MEDALLION_LIGHT: return FORM_CHOICE_LIGHT;
        case ITEM_MEDALLION_SPIRIT: return FORM_CHOICE_SPIRIT;
        case ITEM_MEDALLION_FOREST: return FORM_CHOICE_WIND;
        case ITEM_MEDALLION_SHADOW: return FORM_CHOICE_SHADOW;
        case ITEM_MEDALLION_FIRE: return FORM_CHOICE_FIRE;
#ifdef HYDRO_HOST_MM
        case ITEM_OOT_MASK_PLACEHOLDER:
            return OotMask_CursorIndex() == 6 ? FORM_CHOICE_GERUDO : FORM_CHOICE_NONE;
#else
        case ITEM_MASK_GERUDO: return FORM_CHOICE_GERUDO;
#endif
        default: return FORM_CHOICE_NONE;
    }
}

static int FormChoice_Enabled(int kind) {
    if (kind == FORM_CHOICE_GERUDO) {
#ifdef HYDRO_HOST_MM
        return CVarGetInteger("gForms.Gerudo", 1);
#else
        return CVarGetInteger("gMods.GerudoMaskTransform", 0);
#endif
    }
    return HydroEnabled();
}

static int FormChoice_Owned(int kind) {
    switch (kind) {
        case FORM_CHOICE_WATER: return HydroOwned();
        case FORM_CHOICE_LIGHT: return LuminaryOwned();
        case FORM_CHOICE_SPIRIT: return SoulweaverOwned();
        case FORM_CHOICE_WIND: return ZephyrOwned();
        case FORM_CHOICE_SHADOW: return NightstalkerOwned();
        case FORM_CHOICE_FIRE: return PyrebornOwned();
        case FORM_CHOICE_GERUDO:
#ifdef HYDRO_HOST_MM
            return OotMask_IsOwnedIndex(6) && OotMask_CursorIndex() == 6;
#else
            return CustomForms_GerudoOwned();
#endif
        default: return 0;
    }
}

static int FormChoice_FullActive(Player* p, int kind) {
    switch (kind) {
        case FORM_CHOICE_WATER: return Hydromancer_IsActive(p);
        case FORM_CHOICE_LIGHT: return LuminaryActive(p);
        case FORM_CHOICE_SPIRIT: return SoulweaverActive(p);
        case FORM_CHOICE_WIND: return ZephyrActive(p);
        case FORM_CHOICE_SHADOW: return NightstalkerActive(p);
        case FORM_CHOICE_FIRE: return PyrebornActive(p);
        case FORM_CHOICE_GERUDO:
#ifdef HYDRO_HOST_MM
            return CustomForms_ActiveForm() == CUSTOM_FORM_GERUDO;
#else
            return (TransformMasks_IsTransformedAny() && MmForm_GetCurrentForm() == MM_PLAYER_FORM_GERUDO) ||
                   (CustomForms_ActiveSkin() && !strcmp(CustomForms_ActiveSkin(), "gerudo"));
#endif
        default: return 0;
    }
}

static int FormChoice_AnySpell(Player* p) {
    return Hydromancer_IsActive(p) || LuminaryActive(p) || SoulweaverActive(p) ||
           ZephyrActive(p) || NightstalkerActive(p) || PyrebornActive(p);
}

static void FormChoice_ClearSpells(Player* p) {
    HydroReset(p);
    LuminaryReset(p);
    SoulweaverReset(p);
    ZephyrReset(p);
    NightstalkerReset(p);
    PyrebornReset(p);
}

static int FormChoice_CanStart(PlayState* play, Player* p) {
    /* Keep native dialogue, movement, transformation, Mario and item owners
     * authoritative. A choice is entered on a stable grounded frame only. */
#ifdef HYDRO_HOST_MM
    if (CustomForms_ActiveForm() != CUSTOM_FORM_NONE)
        return 0;
#else
    if (CustomForms_ActiveSkin())
        return 0;
#endif
    return HydroControls(play, p) && Player_BanjoHasGameplayInput(play, p) &&
           (p->actor.bgCheckFlags & BGCHECKFLAG_GROUND) &&
           gSaveContext.gameMode == GAMEMODE_NORMAL && (unsigned)gSaveContext.fileNum < 3u &&
           play->roomCtx.curRoom.num >= 0 && !play->roomCtx.status && play->roomCtx.prevRoom.num < 0 &&
           !HydroFirstPerson(play);
}

static int FormChoice_Request(PlayState* play, Player* p, s32 item) {
    const int kind = FormChoice_Kind(item);
    if (!kind || p != GET_PLAYER(play) || !FormChoice_Enabled(kind) ||
        (kind != FORM_CHOICE_GERUDO && (play->state.input[0].cur.button & BTN_L)))
        return 0;
    /* Pressing the same equipped form again exits through its original
     * native removal path. No extra prompt, magic charge or animation. */
    if (FormChoice_FullActive(p, kind))
        return 0;
    if (kind != FORM_CHOICE_GERUDO && !FormChoice_AnySpell(p) &&
        MedallionCosmeticAppearance(play, p) == kind) {
        if (FormChoice_Owned(kind) && FormChoice_CanStart(play, p))
            Nei_Save()->medallionAppearance = MEDALLION_APPEARANCE_NONE;
        return 1;
    }
    if (sFormChoice.kind)
        return 1;
    if (!FormChoice_Owned(kind) || !FormChoice_CanStart(play, p)) {
        LuminaryError();
        return 1;
    }
    sFormChoice.play = play;
    sFormChoice.player = p;
    sFormChoice.item = item;
    sFormChoice.kind = kind;
    sFormChoice.decision = FORM_CHOICE_CANCEL;
    sFormChoice.scene = play->sceneNum;
    sFormChoice.room = play->roomCtx.curRoom.num;
    sFormChoice.file = gSaveContext.fileNum;
    FormChoice_Hold(p);
    Message_StartTextbox(play, FORM_CHOICE_TEXT_ID, NULL);
    return 1;
}

static int FormChoice_ContextValid(PlayState* play, Player* p) {
    return FormChoice_IsLive(play, p) && sFormChoice.scene == play->sceneNum &&
           sFormChoice.room == play->roomCtx.curRoom.num && sFormChoice.file == gSaveContext.fileNum &&
           gSaveContext.gameMode == GAMEMODE_NORMAL && (unsigned)gSaveContext.fileNum < 3u &&
           play->roomCtx.status == 0 && play->roomCtx.prevRoom.num < 0 &&
           play->pauseCtx.state == 0 && play->transitionTrigger == TRANS_TRIGGER_OFF &&
           play->transitionMode == TRANS_MODE_OFF && !(p->stateFlags1 & PLAYER_STATE1_DEAD) &&
           FormChoice_Enabled(sFormChoice.kind) && FormChoice_Owned(sFormChoice.kind);
}

static void FormChoice_BeginTick(PlayState* play, Player* p) {
    if (p != GET_PLAYER(play))
        return;
    sFormChoice.blockPad = 0;
    if (!sFormChoice.kind)
        return;
    if (!FormChoice_ContextValid(play, p)) {
        FormChoice_Release(play, p, 1);
        return;
    }
    const int closed = play->msgCtx.msgMode == MSGMODE_NONE && play->msgCtx.msgLength == 0;
    if (sFormChoice.closing && closed) {
        p->stateFlags1 &= ~sFormChoice.addedFlags;
        sFormChoice.addedFlags = 0;
        sFormChoice.ready = 1;
        sFormChoice.blockPad = 1;
        play->state.input[0].cur.button = 0;
        play->state.input[0].press.button = 0;
        play->state.input[0].rel.button = 0;
        return;
    }
    if (FormChoice_Text(play) != FORM_CHOICE_TEXT_ID || closed) {
        FormChoice_Release(play, p, 0);
        return;
    }
    FormChoice_Hold(p);
    sFormChoice.blockPad = 1;
    Input* pad = &play->state.input[0];
    pad->cur.button &= BTN_A | BTN_B | BTN_CUP;
    pad->press.button &= BTN_A | BTN_B | BTN_CUP;
    pad->rel.button &= BTN_A | BTN_B | BTN_CUP;
    if (sFormChoice.closing)
        return;
    if (pad->press.button & BTN_B) {
        sFormChoice.decision = FORM_CHOICE_CANCEL;
    } else if (Message_GetState(&play->msgCtx) == TEXT_STATE_CHOICE && Message_ShouldAdvance(play)) {
        sFormChoice.decision = play->msgCtx.choiceIndex == 0 ? FORM_CHOICE_FULL :
                               play->msgCtx.choiceIndex == 1 ? FORM_CHOICE_APPEARANCE : FORM_CHOICE_CANCEL;
    } else {
        return;
    }
    sFormChoice.closing = 1;
    pad->press.button &= ~(BTN_A | BTN_B | BTN_CUP);
    Message_CloseTextbox(play);
}

static void FormChoice_FilterPad(PlayState* play, Player* p, Input* input) {
    if (FormChoice_IsLive(play, p) && (sFormChoice.kind || sFormChoice.blockPad)) {
        memset(input, 0, sizeof(*input));
        FormChoice_StopMotion(p);
    }
}

static void FormChoice_EndTick(PlayState* play, Player* p) {
    if (!sFormChoice.ready || !FormChoice_IsLive(play, p))
        return;
    const int kind = sFormChoice.kind;
    const s32 item = sFormChoice.item;
    const int decision = sFormChoice.decision;
    const int valid = FormChoice_ContextValid(play, p);
    FormChoice_Release(play, p, 0);
    if (!valid || decision == FORM_CHOICE_CANCEL)
        return;
    /* Revalidate after native closing and release; never pay or transform
     * while the textbox, another form, or a cutscene owns the player. */
    if (!FormChoice_CanStart(play, p) || FormChoice_Kind(item) != kind) {
        LuminaryError();
        return;
    }
    if (kind == FORM_CHOICE_GERUDO) {
        CVarSetInteger(FORM_CHOICE_GERUDO_CVAR, decision == FORM_CHOICE_FULL);
    } else if (decision == FORM_CHOICE_APPEARANCE) {
        FormChoice_ClearSpells(p);
        Nei_Save()->medallionAppearance = kind;
        return;
    }
    /* The original entry functions own magic checks, costs, abilities,
     * animation and exits. Do not duplicate any of their transactions. */
    sMedallionExplicitItemUse = 1;
#ifdef HYDRO_HOST_MM
    Player_UseItem(play, p, (ItemId)item);
#else
    Player_UseItem(play, p, item);
#endif
    sMedallionExplicitItemUse = 0;
}

#undef FORM_CHOICE_FREEZE
#undef FORM_CHOICE_GERUDO_CVAR
