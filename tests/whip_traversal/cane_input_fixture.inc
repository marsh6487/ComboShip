#include "mods/items/logic/item_cane_of_somaria.h"

static u8 caneType, caneSkill;
static struct {
    bool active;
    u16 caneButtons;
    u16 summonHold;
} sUhMode;
static struct { Actor* held; } sUltrahand;
static struct { unsigned count; } sFuse;
static auto& ultrahandMode = sUhMode.active;
static auto& ultrahandButtons = sUhMode.caneButtons;
static unsigned grabs, throws, casts, recalls, releases;

u8 Cane_GetType(void) { return caneType; }
u8 Cane_GiveSkill(u8) { return 1; }
u8 Nei_CaneOwned() { return 1; }
u8 Nei_CaneActiveSkill() { return caneSkill; }
s32 CustomItems_IsBlocked(Player*, PlayState* state) { return state->transitionTrigger == TRANS_TRIGGER_START; }
static u8 IsItemEquipped(u8 item) { return item == ITEM_CANE_OF_SOMARIA; }
void ItemEquip_PlayUnequipSFXForAction(PlayState*, Player*, s32) {}

u8 Pacci_UltrahandModeActive() { return ultrahandMode; }
void Pacci_UltrahandModeEnter(PlayState*, Player*, u16 buttons) {
    ultrahandMode = true;
    ultrahandButtons = buttons;
}
static void Pacci_BlueprintSummon(PlayState*, Player*) { ++recalls; }
void Pacci_ReleaseAll(PlayState*) {
    ++releases;
    sUhMode = {};
    sUltrahand = {};
    sFuse = {};
}
void Pacci_UltrahandModeExit(PlayState*) { ultrahandMode = false; }
u8 Pacci_UltrahandModeUpdate(PlayState* state, Player*) {
    if (state->state.input[0].press.button & BTN_A) {
        ++grabs;
    }
    if (state->state.input[0].press.button & BTN_B) {
        ultrahandMode = false;
    }
    return 1;
}

// Target selection, actor physics, sound, and rendering are service boundaries.
// Input ownership, equip timing, hold thresholds, and cast timing are production.
void Pacci_SetUltrahandArmed(u8) {}
void Pacci_DropUltrahand() {}
void Pacci_LiftCancel() {}
void Pacci_LiftUpdate(PlayState*, Player*) {}
u8 Pacci_LiftTryGrab(PlayState*, Player*) { ++grabs; return 1; }
void Pacci_LiftThrow(PlayState*, Player*) { ++throws; }
void PacciFlipVfx_Stop() {}
void PacciFlipVfx_Update(PlayState*, Player*) {}
void Pacci_CleanupPool() {}
void CaneSummon_CleanupPool() {}
void Pacci_UpdateUltrahand(PlayState*, Player*) {}
void Pacci_HighlightUltrahandTarget(PlayState*) {}
u8 Pacci_IsHoldingUltrahand() { return 0; }
void Pacci_FuseUpdatePreview(PlayState*, Player*) {}
void Pacci_PlaceUpdatePreview(PlayState*) {}
void Pacci_HighlightLiftTarget(PlayState*) {}
void Pacci_HighlightEnemyTarget(PlayState*, u8) {}
void Trirod_Aim(Player*, PlayState*) {}
u8 Trirod_OnPress(Player*, PlayState*) { return 0; }

static void Cane_CycleSummon(Player*, PlayState*, s8) {}
static u8 Cane_SkillNeedsAim(u8) { return 0; }
static void Cane_UpdatePreview(Player*, PlayState*, u8) {}
static u8 Cane_CanCast(Player*, PlayState*, u8) { return 1; }
static void Cane_PlayError(Player*, PlayState*) { abort(); }
static void Cane_FireSkill(Player*, PlayState*, u8 skill) {
    require(skill == CANE_SKILL_PACCI_FLIP, "tap casts the selected Pacci skill");
    ++casts;
}
static void Cane_StartCastAnim(Player*, PlayState*, u8 skill) {
    shSomariaAnimating = 1;
    shSomariaAnimTimer = 0;
    canePendingSkill = skill;
}
static void Cane_StartCastAnimNoFire(Player*, PlayState*) {}

#include "cane_production.inc"

static void stepCane() {
    ++play.gameplayFrames;
    Handle_CaneOfSomaria(&player, &play);
}

static void checkCaneInputs() {
    play = {}; player = {}; gCustomItemState = {}; whipInput = {};
    sSomariaEquipState = {}; ultrahandMode = false; grabs = throws = casts = 0;
    caneType = CANE_TYPE_ULTRAHAND;
    caneSkill = CANE_SKILL_PACCI_ULTRAHAND;
    whipInput.equippedButton = BTN_DUP;
    whipInput.wasEquipped = whipInput.isPressed = 1;
    stepCane();
    require(shSomariaActive && !ultrahandMode, "first Ultrahand press draws the cane");
    stepCane();
    require(ultrahandMode && ultrahandButtons == BTN_DUP, "second press opens D-pad Ultrahand");
    for (int frame = 0; frame < PACCI_UH_SUMMON_HOLD; ++frame) {
        Pacci_UltrahandRecallTick(&play, &player, BTN_DUP);
    }
    require(recalls == 1, "holding the D-pad entry binding recalls the blueprint");
    Pacci_UltrahandRecallTick(&play, &player, 0);
    sUltrahand.held = &player.actor;
    for (int frame = 0; frame <= PACCI_UH_SUMMON_HOLD; ++frame) {
        Pacci_UltrahandRecallTick(&play, &player, BTN_DUP);
    }
    require(recalls == 1, "moving a held prop cannot recall another blueprint");
    whipInput = {}; // The D-pad owner now hides this binding from ordinary item scans.
    play.state.input[0].press.button = BTN_A;
    stepCane();
    require(grabs == 1 && ultrahandMode, "A is routed to Ultrahand with its normal binding masked");
    play.state.input[0].press.button = BTN_B;
    stepCane();
    require(!ultrahandMode && Cane_UltrahandOwnsInput(&play), "Ultrahand owns the frame it exits");
    Input native = {};
    native.press.button = BTN_A | BTN_B | BTN_DUP | BTN_START;
    Cane_FilterPlayerInput(&play, &native);
    require(native.press.button == BTN_START, "exit consumes B and leaves Start available");
    stepCane();
    require(!Cane_UltrahandOwnsInput(&play), "normal item input returns next frame");
    play.transitionTrigger = TRANS_TRIGGER_START;
    Pacci_UhAbortTick(&play);
    require(!sUltrahand.held && releases == 1, "scene transition releases an outstanding drop");
    play.transitionTrigger = TRANS_TRIGGER_OFF;

    caneType = CANE_TYPE_PACCI;
    caneSkill = CANE_SKILL_PACCI_FLIP;
    whipInput.equippedButton = BTN_CLEFT;
    whipInput.wasEquipped = whipInput.isPressed = whipInput.isHeld = 1;
    ++play.gameplayFrames;
    Player_InitCaneOfSomariaIA(&play, &player); // OoT completes draw before this tick.
    Handle_CaneOfSomaria(&player, &play);
    require(!caneHoldTimer && !casts, "the press that draws Pacci does not cast");
    whipInput.isPressed = whipInput.isHeld = 0;
    stepCane();

    whipInput.isPressed = whipInput.isHeld = 1;
    stepCane();
    whipInput.isPressed = whipInput.isHeld = 0;
    stepCane();
    require(shSomariaAnimating && !casts, "Pacci tap schedules the cast when released");
    for (int frame = 0; frame < CANE_CAST_TIMEOUT_FRAMES; ++frame) {
        stepCane(); // No upper-action callback while another native action is playing.
    }
    require(casts == 1 && !shSomariaAnimating, "Pacci fires exactly once and recovers without its animation");

    whipInput.isPressed = whipInput.isHeld = 1;
    stepCane();
    whipInput.isPressed = 0;
    for (int frame = 1; frame < CANE_LIFT_HOLD_FRAMES; ++frame) {
        stepCane();
    }
    require(grabs == 2, "holding Pacci grabs once at the lift threshold");
    whipInput.isHeld = 0;
    stepCane();
    require(throws == 1 && casts == 1, "releasing after a lift throws once");
}
