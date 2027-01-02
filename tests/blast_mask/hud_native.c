/* Run Interface_Draw's A label and B icon/label branches with native GBI commands.
 * Graphics bookkeeping, item icons and window geometry are boundary doubles.
 */
#include "global.h"
#include "mods/ext_buttons/ext_buttons.h"
#include "mods/transformation_masks/mm_mask_wear.h"
#include "mods/transformation_masks/transformation_masks.h"
#include "soh/Enhancements/cosmetics/cosmeticsTypes.h"
#include "soh/OTRGlobals.h"
#include "combo/hud/BanjoHudDraw.h"
#include <assert.h>

/* NATIVE_HUD_DEFINES */

static s16 Top_HUD_Margin, Left_HUD_Margin, Right_HUD_Margin;
int BlastTest_BIconCount;
static BanjoHudActions sBanjoHud;
static bool sMinimalUi;

BanjoHudActions BanjoMask_GetHudActions(const PlayState* play, const Player* player) {
    assert(player == GET_PLAYER(play));
    return sBanjoHud;
}

void FrameInterpolation_RecordOpenChild(const void* key, int line) {}
void FrameInterpolation_RecordCloseChild(void) {}
void Graph_OpenDisps(Gfx** refs, GraphicsContext* gfx, const char* file, s32 line) {}
void Graph_CloseDisps(Gfx** refs, GraphicsContext* gfx, const char* file, s32 line) {}

/* NATIVE_DRAW_ACTION_LABEL */

u8 MasterCycle_IsRiding(void) { return 0; }
u8 TransformMasks_IsTransformed(void) { return 0; }
u8 TransformMasks_IsFDSkinMode(void) { return 0; }
s32 Player_GetItemOnButton(PlayState* play, s32 index) {
    assert(false && "Fierce Deity sword fallback must stay inactive in the Blast Mask HUD fixture");
    return ITEM_NONE;
}
u16 ExtButton_GetItem(s32 button) { return gSaveContext.equips.buttonItems[button]; }
void* ExtInv_GetItemIcon(u16 item) { return NULL; }
void* PikaMode_ButtonIcon(s32 button, void* texture) { return texture; }
void Interface_DrawItemIconTexture(PlayState* play, void* texture, s16 button) {
    assert(button == 0);
    ++BlastTest_BIconCount;
}
void Interface_DrawAmmoCount(PlayState* play, s16 button, s16 alpha) {}
s32 Flags_GetSwitch(PlayState* play, s32 flag) { return 0; }
f32 OTRGetDimensionFromLeftEdge(f32 value) { return value; }
f32 OTRGetDimensionFromRightEdge(f32 value) { return value; }
s16 OTRGetRectDimensionFromRightEdge(f32 value) { return (s16)value; }
s16 OTRGetRectDimensionFromLeftEdge(f32 value) { return (s16)value; }

void BlastTest_DrawB(PlayState* play) {
    InterfaceContext* interfaceCtx = &play->interfaceCtx;
    PauseContext* pauseCtx = &play->pauseCtx;
    Player* player = GET_PLAYER(play);
    GraphicsContext* __gfxCtx = play->state.gfxCtx;
    bool fullUi = !sMinimalUi;
    s32 languageOffset = gSaveContext.language;
    if (languageOffset == LANGUAGE_JPN) languageOffset = LANGUAGE_ENG;
    BlastTest_BIconCount = 0;
    /* NATIVE_B_HUD */
}

static void DrawA(PlayState* play) {
    InterfaceContext* interfaceCtx = &play->interfaceCtx;
    PauseContext* pauseCtx = &play->pauseCtx;
    Player* player = GET_PLAYER(play);
    bool fullUi = !sMinimalUi;
    /* NATIVE_BANJO_HUD_ACTIONS */
    /* NATIVE_A_HUD */
}

static void AssertLabels(PlayState* play, Gfx* start, const void* const* labels, size_t count) {
    size_t label = 0;
    for (Gfx* cmd = start; cmd < play->state.gfxCtx->overlay.p; ++cmd) {
        if ((cmd->words.w0 >> 24) == G_SETTIMG) {
            assert(label < count && (const void*)cmd->words.w1 == labels[label]);
            ++label;
        }
    }
    assert(label == count);
}

static void CheckA(PlayState* play, u16 action, const void* label) {
    play->interfaceCtx.unk_1F0 = action;
    Gfx* start = play->state.gfxCtx->overlay.p;
    DrawA(play);
    AssertLabels(play, start, &label, 1);
    play->state.gfxCtx->overlay.p = start;
}

static void CheckB(PlayState* play, const void* const* labels, size_t count) {
    Gfx* start = play->state.gfxCtx->overlay.p;
    BlastTest_DrawB(play);
    AssertLabels(play, start, labels, count);
    assert(BlastTest_BIconCount == 0);
    play->state.gfxCtx->overlay.p = start;
}

void BlastTest_CheckBanjoHud(PlayState* play) {
    InterfaceContext* hud = &play->interfaceCtx;
    hud->aAlpha = 255;
    sBanjoHud = (BanjoHudActions){ .active = true, .a = BANJO_HUD_JUMP, .b = BANJO_HUD_ROLL };
    CheckA(play, DO_ACTION_NONE, sBanjoHudJump);
    const void* roll[] = { sBanjoHudRoll };
    CheckB(play, roll, ARRAY_COUNT(roll));

    sBanjoHud = (BanjoHudActions){ .active = true, .forwardEgg = true, .a = BANJO_HUD_BACKFLIP,
                                  .b = BANJO_HUD_TOSS_EGG };
    sMinimalUi = true;
    const u8 bStatus = gSaveContext.buttonStatus[0];
    gSaveContext.buttonStatus[0] = BTN_DISABLED;
    CheckA(play, DO_ACTION_NONE, sBanjoHudBackflip);
    const void* eggs[] = { sBanjoHudTossEgg, sBanjoHudForwardEgg };
    CheckB(play, eggs, ARRAY_COUNT(eggs));
    gSaveContext.buttonStatus[0] = bStatus;

    static char talk[] = "native talk";
    static char open[] = "native open";
    hud->doActionSegment[0] = talk;
    CheckA(play, DO_ACTION_SPEAK, talk);
    hud->doActionSegment[1] = open;
    hud->unk_1EC = 2;
    CheckA(play, DO_ACTION_OPEN, open);

    sBanjoHud = (BanjoHudActions){ .active = true };
    hud->unk_1F0 = DO_ACTION_NONE;
    Gfx* start = play->state.gfxCtx->overlay.p;
    DrawA(play);
    AssertLabels(play, start, NULL, 0);
    play->state.gfxCtx->overlay.p = start;
    CheckB(play, NULL, 0);
    sMinimalUi = false;
    sBanjoHud = (BanjoHudActions){ 0 };
}
