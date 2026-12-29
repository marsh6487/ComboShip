#include "global.h"

#include "2s2h/BenGui/CosmeticEditor.h"
#include "2s2h/BenGui/HudEditor.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/Rando/RupeeCounterDigits.h"
#include "PR/gs2dex.h"
#include "interface/parameter_static/parameter_static.h"
#include "gameplay/banjo/BanjoMask.h"
#include "ui_visibility.h"
#include "z64snap.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define PICKUP_COUNTER_WALLET_MM
#include "hud/PickupCounterWallet.h"
#undef PICKUP_COUNTER_WALLET_MM
#include "hud/DungeonKeyHud.h"

static int minimal, enabled, hidden, minimapDisabled;
static bool banjoEquipped;
static int hearts, magic, buttons, bIcons, cIcons, aLabels, dIcons, clocks,
    minigames, timers;
static int photoStarts, compressed, hooks, storyDraws;
static Gfx* storyCommand;
static Gfx* clockCommand;
static int keyStrip, keyStripRight, keyIconDraws, keyDigitDraws;
static int pickupCounter, hideWallet, rupeeIconDraws, rupeeLayoutRecords;
static Color_RGBA8 rupeeIconPrim;
static int layoutEditing, keyLayoutRecords;
static float keyLayoutX, keyLayoutY, keyLayoutWidth, keyLayoutHeight;
static HudEditorElementMode keyMode;
static s16 keyIconX, keyIconY, keyDigitX, keyDigitY;
static const char keyDigitTexture[] = "key digit fixture";
SaveContext gSaveContext;
u32 gUpgradeMasks[8];
u8 gUpgradeShifts[8];
u16 gUpgradeCapacities[8][4] = {{0}};
static RegEditor editor;
RegEditor *gRegEditor = &editor;
static Gfx buffer[8192];
static Gfx work[512], xlu[512], overlay[8192], debug[512];
static Vtx vertices[64];
static TexturePtr sStoryTextures[2], sStoryTLUTs[2], sCounterTextures[10];
static Color_RGB16 sMinigameCountdownPrimColors[4];
static TexturePtr sMinigameCountdownTextures[4];
static s16 sMinigameCountdownTexWidths[4];
static Gfx sScreenFillSetupDL[1];
static s16 sPictoState;
enum {
  PICTO_BOX_STATE_OFF,
  PICTO_BOX_STATE_LENS,
  PICTO_BOX_STATE_SETUP_PHOTO,
  PICTO_BOX_STATE_PHOTO
};
enum { ucode_s2dex = 1 };
GfxMasterList D_0E000000;
u8 gWorkBuffer[PICTO_PHOTO_WIDTH * PICTO_PHOTO_HEIGHT];
HudEditorElement hudEditorElements[HUD_EDITOR_ELEMENT_MAX];
HudEditorElementID hudEditorActiveElement;

int UiVisibility_IsEnabled(void) { return enabled; }
int UiVisibility_IsHidden(void) { return enabled && hidden; }
bool BanjoMask_IsEquipped(const PlayState *play, const Player *player) {
  return banjoEquipped && player == GET_PLAYER(play);
}
s32 CVarGetInteger(const char *key, s32 fallback) {
  if (!strcmp(key, DUNGEON_KEY_HUD_STRIP_CVAR))
    return keyStrip;
  if (!strcmp(key, DUNGEON_KEY_HUD_RIGHT_CVAR))
    return keyStripRight;
  if (!strcmp(key, "gEnhancements.MinimalUI"))
    return minimal;
  if (!strcmp(key, "gEnhancements.Dpad.DpadEquips"))
    return 1;
  if (!strcmp(key, "gEnhancements.PickupCounter"))
    return pickupCounter;
  if (!strcmp(key, "gEnhancements.PickupCounterHideHudRupees"))
    return hideWallet;
  return fallback;
}
bool GameInteractor_Should(GIVanillaBehavior flag, uint32_t result, ...) {
  return result;
}
void GameInteractor_ExecuteOnInterfaceDrawStart(void) { ++hooks; }
void Graph_OpenDisps(Gfx **refs, Gfx *values, GraphicsContext *gfx,
                     const char *file, s32 line) {}
void Graph_CloseDisps(Gfx **refs, Gfx *values, GraphicsContext *gfx,
                      const char *file, s32 line) {}
void FrameInterpolation_RecordOpenChild(const void *a, int b) {}
void FrameInterpolation_RecordCloseChild(void) {}
void *Graph_Alloc(GraphicsContext *gfx, size_t size) { return vertices; }
void gSPSegment(void *p, int segment, uintptr_t value) {}
void gSPInvalidateTexCache(Gfx *p, uintptr_t value) {}
void gSPDisplayList(Gfx *p, Gfx *list) {}
void gSPVertex(Gfx *p, uintptr_t v, int n, int v0) {}
void gDPSetPrimColorOverride(Gfx *p, u8 m, u8 l, u8 r, u8 g, u8 b, u8 a,
                             const char *id) {
  if (!strcmp(id, COSMETIC_ID("HUD.RupeeIcon")))
    rupeeIconPrim = (Color_RGBA8){r, g, b, a};
}
void Matrix_Translate(f32 x, f32 y, f32 z, MatrixMode mode) {}
void Matrix_Scale(f32 x, f32 y, f32 z, MatrixMode mode) {}
Mtx *Matrix_Finalize(GraphicsContext *gfx) { return (Mtx *)vertices; }
void Gfx_SetupDL39_Overlay(GraphicsContext *gfx) {}
void Gfx_SetupDL39_Opa(GraphicsContext *gfx) {}
void Gfx_SetupDL42_Overlay(GraphicsContext *gfx) {}
void Interface_SetVertices(PlayState *play) {}
void Interface_SetOrthoView(InterfaceContext *ctx) {}
void LifeMeter_Draw(PlayState *play) { ++hearts; }
void Magic_DrawMeter(PlayState *play) { ++magic; }
void Map_DrawMinimap(PlayState *play) {}
void Attention_Draw(Attention *attention, PlayState *play) {}
void Interface_DrawItemButtons(PlayState *play) { ++buttons; }
void Interface_DrawBButtonIcons(PlayState *play) { ++bIcons; }
void Interface_DrawCButtonIcons(PlayState *play) { ++cIcons; }
void Interface_DrawDButtonIcons(PlayState *play) { ++dIcons; }
void Interface_DrawAButton(PlayState *play) { ++aLabels; }
void Interface_DrawPauseMenuEquippingIcons(PlayState *play) {}
void Interface_DrawClock(PlayState *play) {
  ++clocks;
  clockCommand = play->state.gfxCtx->overlay.p;
  clockCommand->words.w0 = 0x12345678u;
  ++play->state.gfxCtx->overlay.p;
}
void Interface_DrawPerfectLetters(PlayState *play) {}
void Interface_DrawMinigameIcons(PlayState *play) { ++minigames; }
void Interface_DrawTimers(PlayState *play) { ++timers; }
void Sm64CapsHud_DrawImGui(void) {}
void Message_StartTextbox(PlayState *play, u16 id, Actor *actor) {
  assert(id == 0xF8);
  ++photoStarts;
}
void Interface_SetHudVisibility(u16 value) {
  gSaveContext.hudVisibility = value;
}
void Play_CompressI8ToI5(void *input, void *output, size_t size) {
  ++compressed;
}
void Prerender_DrawBackground2D(Gfx **p, void *image, void *tlut, u16 width,
                                u16 height, u8 fmt, u8 siz, u16 tt, u16 tw,
                                f32 x, f32 y, f32 scaleX, f32 scaleY,
                                u32 flags) {
  ++storyDraws;
  storyCommand = (*p)++;
  storyCommand->words.w0 = 0x12344321u;
}
uint32_t SysUcode_GetUCode(void) { return 0; }
s16 Inventory_GetSkullTokenCount(s16 scene) { return 0; }
bool MmHudLayout_IsEditing(void) { return layoutEditing; }
void MmHudLayout_BeginFrame(void) {}
void MmHudLayout_Record(HudLayoutId id, float x, float y, float width,
                        float height) {
  if (layoutEditing && id == HUD_LAYOUT_KEYS) {
    ++keyLayoutRecords;
    keyLayoutX = x;
    keyLayoutY = y;
    keyLayoutWidth = width;
    keyLayoutHeight = height;
  }
}
void HudEditor_RecordLayoutRect(HudLayoutId id, f32 x, f32 y, f32 width,
                                f32 height) {
  // The rupee digits share this layout ID with the square icon.
  if (id == HUD_LAYOUT_RUPEES && width == 16 && height == 16) {
    assert(x == 26 && y == 206);
    ++rupeeLayoutRecords;
  }
}
void HudEditor_SetActiveElement(HudEditorElementID id) {
  hudEditorActiveElement = id;
}
bool HudEditor_IsActiveElementHidden(void) {
  return hudEditorActiveElement == HUD_EDITOR_ELEMENT_KEY_COUNTER &&
         keyMode == HUD_EDITOR_ELEMENT_MODE_HIDDEN;
}
bool HudEditor_ShouldOverrideDraw(void) {
  return hudEditorActiveElement == HUD_EDITOR_ELEMENT_KEY_COUNTER &&
         keyMode != HUD_EDITOR_ELEMENT_MODE_VANILLA;
}
void HudEditor_ModifyRectPosValues(s16 *x, s16 *y) {
  assert(HudEditor_ShouldOverrideDraw());
  assert(*x == 26 && *y == 190);
  *x = 68;
  *y = 112;
}
void HudEditor_ModifyDrawValues(s16 *x, s16 *y, s16 *w, s16 *h, s16 *dx,
                                s16 *dy) {}
f32 OTRGetRectDimensionFromLeftEdge(f32 value) { return value; }
f32 OTRGetRectDimensionFromRightEdge(f32 value) { return value; }
Gfx *Gfx_DrawTexRectIA8(Gfx *p, TexturePtr tex, s16 w, s16 h, s16 x, s16 y,
                        s16 rw, s16 rh, u16 dx, u16 dy) {
  if (tex == gSmallKeyCounterIconTex) {
    ++keyIconDraws;
    keyIconX = x;
    keyIconY = y;
  } else if (tex == gRupeeCounterIconTex) {
    assert(hudEditorActiveElement == HUD_EDITOR_ELEMENT_RUPEE_COUNTER);
    assert(w == 16 && h == 16 && x == 26 && y == 206 && rw == 16 && rh == 16);
    assert(dx == (1 << 10) && dy == (1 << 10));
    ++rupeeIconDraws;
    p->words.w0 = 0x72555045u; // Retained wallet-icon command.
  }
  return p + 1;
}
Gfx *Gfx_DrawTexRectI8(Gfx *p, TexturePtr tex, s16 w, s16 h, s16 x, s16 y,
                       s16 rw, s16 rh, u16 dx, u16 dy) {
  if (hudEditorActiveElement == HUD_EDITOR_ELEMENT_RUPEE_COUNTER)
    p->words.w0 = 0x44494749u; // Retained wallet-digit command.
  if (tex == keyDigitTexture) {
    ++keyDigitDraws;
    keyDigitX = x;
    keyDigitY = y;
  }
  return p + 1;
}
Gfx *Gfx_DrawTexQuadIA8(Gfx *p, TexturePtr tex, s16 w, s16 h, u16 point) {
  return p + 1;
}
#define DUNGEON_KEY_DRAW_IA8 Gfx_DrawTexRectIA8
#define DUNGEON_KEY_DRAW_I8 Gfx_DrawTexRectI8
#include "hud/DungeonKeyHudDraw.h"
#undef DUNGEON_KEY_DRAW_IA8
#undef DUNGEON_KEY_DRAW_I8
Color_RGBA8 CosmeticEditor_GetChangedColor(u8 r, u8 g, u8 b, u8 a,
                                           const char *id) {
  return (Color_RGBA8){r, g, b, a};
}
s32 GetItem_GetDungeonItemColor(s32 owner, Color_RGBA8 *color) { return false; }
/* PRODUCTION */

static void CheckWalletIcon(PlayState *play) {
  const Color_RGB16 primary = {171, 83, 219};
  const Color_RGB16 environment = {6, 50, 8};
  Gfx commands[3] = {0};
  play->state.running = true;
  play->sceneId = SCENE_20SICHITAI2;
  play->interfaceCtx.magicAlpha = 191;
  rupeeIconDraws = rupeeLayoutRecords = 0;
  hideWallet = 1;

  assert(Interface_DrawRupeeIcon(play, commands, primary, environment) == commands + 3);
  assert(rupeeIconDraws == 1 && rupeeLayoutRecords == 1);
  assert(rupeeIconPrim.r == primary.r && rupeeIconPrim.g == primary.g &&
         rupeeIconPrim.b == primary.b && rupeeIconPrim.a == 191);
  assert((commands[1].words.w0 >> 24) == G_SETENVCOLOR);
  assert(commands[1].words.w1 == 0x063208FF);

  pickupCounter = 1;
  assert(Interface_DrawRupeeIcon(play, commands, primary, environment) == commands + 2);
  assert(rupeeIconDraws == 1 && rupeeLayoutRecords == 1);

  play->sceneId = SCENE_8ITEMSHOP;
  assert(Interface_DrawRupeeIcon(play, commands, primary, environment) == commands + 3);
  assert(rupeeIconDraws == 2 && rupeeLayoutRecords == 2);

  play->interfaceCtx.magicAlpha = 0;
  Interface_DrawRupeeIcon(play, commands, primary, environment);
  assert(rupeeIconPrim.a == 0 && rupeeLayoutRecords == 2);
}

int main(void) {
  GraphicsContext gfx = {0};
  PlayState play = {0};
  Player player = {0};
  ActionLabel labels[2] = {0};
  char *icons[4] = {0};
  play.state.gfxCtx = &gfx;
  play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
  play.interfaceCtx.actionVtx = vertices;
  play.interfaceCtx.doActionSegment = labels;
  play.interfaceCtx.iconItemSegment = icons;
  player.transformation = PLAYER_FORM_HUMAN;
  gSaveContext.save.playerForm = PLAYER_FORM_HUMAN;
  gSaveContext.save.saveInfo.playerData.health = 0x30;
  gSaveContext.save.saveInfo.playerData.healthCapacity = 0x30;
  gSaveContext.magicState = MAGIC_STATE_IDLE;
  for (int hide = 0; hide < 3; ++hide) {
    gfx.work.p = work;
    gfx.work.d = work + 512;
    gfx.polyOpa.p = buffer;
    gfx.polyOpa.d = buffer + 8192;
    gfx.polyXlu.p = xlu;
    gfx.polyXlu.d = xlu + 512;
    gfx.overlay.p = overlay;
    gfx.overlay.d = overlay + 8192;
    gfx.debug.p = debug;
    gfx.debug.d = debug + 512;
    minimal = 1;
    enabled = 0;
    R_MINIMAP_DISABLED = 1;
    hearts = magic = buttons = bIcons = cIcons = aLabels = dIcons = 0;
    Interface_Draw(&play);
    assert(hearts == 0 && magic == 0 && buttons == 0);
    assert(cIcons == 1 && dIcons == 1 && aLabels == 1);
    --gSaveContext.save.saveInfo.playerData.health;
    gSaveContext.magicState = MAGIC_STATE_CONSUME_SETUP;
    Interface_Draw(&play);
    assert(hearts == 1 && magic == 1);
    ++gSaveContext.save.saveInfo.playerData.health;
    gSaveContext.magicState = MAGIC_STATE_IDLE;
    R_MINIMAP_DISABLED = 0;
    Interface_Draw(&play);
    assert(hearts == 2 && magic == 2 && buttons == 1);
    R_MINIMAP_DISABLED = 1;
    play.pauseCtx.state = PAUSE_STATE_MAIN;
    Interface_Draw(&play);
    assert(hearts == 3 && buttons == 2);
    play.pauseCtx.state = PAUSE_STATE_OFF;
    enabled = 1;
    hidden = hide == 1;
    sPictoState = PICTO_BOX_STATE_SETUP_PHOTO;
    play.actorCtx.flags |= ACTORCTX_FLAG_PICTO_BOX_ON;
    Gfx *start = gfx.overlay.p;
    int oldPhoto = photoStarts, oldClock = clocks;
    Interface_Draw(&play);
    assert(photoStarts == oldPhoto + 1 && sPictoState == PICTO_BOX_STATE_PHOTO);
    assert(clocks == oldClock + 1 && hearts == 4 && buttons == 3);
    assert(gfx.overlay.p > start); // The active keep/discard photo remains visible.
    play.actorCtx.flags &= ~ACTORCTX_FLAG_PICTO_BOX_ON;
    Interface_Draw(&play);
    assert(compressed == hide + 1 && sPictoState == PICTO_BOX_STATE_OFF);
    // Returning to gameplay restores passive suppression without changing the bit.
    start = gfx.overlay.p;
    Interface_Draw(&play);
    assert(hidden ? gfx.overlay.p == start : gfx.overlay.p > start);
    assert(UiVisibility_IsHidden() == hidden);
    // Lens controls render only in the native pictograph lens state.
    sPictoState = PICTO_BOX_STATE_LENS;
    start = gfx.overlay.p;
    Interface_Draw(&play);
    assert(gfx.overlay.p > start);
    sPictoState = PICTO_BOX_STATE_OFF;
    // Grandmother's story image is retained; no HUD commands leak around it.
    play.interfaceCtx.storyDmaStatus = STORY_DMA_DONE;
    int priorStory = storyDraws;
    start = gfx.overlay.p;
    Interface_Draw(&play);
    assert(storyDraws == priorStory + 1 && storyCommand >= start && storyCommand < gfx.overlay.p);
    assert(storyCommand->words.w0 == 0x12344321u);
    if (hidden) assert(clockCommand >= gfx.overlay.p);
    play.interfaceCtx.storyDmaStatus = STORY_DMA_IDLE;
    play.interfaceCtx.screenFillAlpha = 80;
    start = gfx.overlay.p;
    Interface_Draw(&play);
    assert(gfx.overlay.p > start); // World fade survives even when hidden.
    play.interfaceCtx.screenFillAlpha = 0;
  }
  assert(hooks > 0 && timers > 0 && minigames > 0);
  minimal = 0;
  enabled = 0;
  int previousCIcons = cIcons;
  int previousDIcons = dIcons;
  int previousALabels = aLabels;
  banjoEquipped = true;
  Interface_Draw(&play);
  assert(cIcons == previousCIcons && dIcons == previousDIcons && aLabels == previousALabels + 1);
  play.pauseCtx.state = PAUSE_STATE_MAIN;
  Interface_Draw(&play);
  assert(cIcons == previousCIcons + 1 && dIcons == previousDIcons + 1);
  play.pauseCtx.state = PAUSE_STATE_OFF;
  banjoEquipped = false;
  play.sceneId = SCENE_MITURIN;
  play.interfaceCtx.magicAlpha = 255;
  DUNGEON_KEY_COUNT(gSaveContext.mapIndex) = 3;
  sCounterTextures[3] = (TexturePtr)keyDigitTexture;
  hudEditorElements[HUD_EDITOR_ELEMENT_KEY_COUNTER].defaultX = 26;
  hudEditorElements[HUD_EDITOR_ELEMENT_KEY_COUNTER].defaultY = 190;
  keyStrip = 1;
  const u8 *leftPlacard = DungeonKeyHud_PlacardMask(false);
  const u8 *rightPlacard = DungeonKeyHud_PlacardMask(true);
  const int width = DUNGEON_KEY_PLACARD_MASK_WIDTH;
  const int middle = DUNGEON_KEY_PLACARD_MASK_HEIGHT / 2 * width;
  assert(rightPlacard[0] == 0 && rightPlacard[middle] > 0);
  assert(rightPlacard[middle + 24] == 255 && rightPlacard[middle + 95] < 110);
  assert(rightPlacard[middle + width - 1] == 0);
  for (int y = 0; y < DUNGEON_KEY_PLACARD_MASK_HEIGHT; ++y)
    for (int x = 0; x < width; ++x)
      assert(leftPlacard[y * width + x] == rightPlacard[(y + 1) * width - 1 - x]);
  keyMode = HUD_EDITOR_ELEMENT_MODE_VANILLA;
  Interface_Draw(&play);
  assert(keyIconDraws == 1 && keyIconX == 12 && keyIconY == 137);
  assert(keyDigitDraws == 1 && keyDigitX == 28 && keyDigitY == 137);
  assert(keyLayoutRecords == 0);
  layoutEditing = 1;
  keyStripRight = 1;
  Interface_Draw(&play);
  assert(keyIconDraws == 2 && keyIconX == SCREEN_WIDTH - 44 && keyIconY == 137);
  assert(keyLayoutRecords == 1 && keyLayoutX == SCREEN_WIDTH - 56 && keyLayoutY == 137);
  assert(keyLayoutWidth == 56 && keyLayoutHeight == 16);
  keyMode = HUD_EDITOR_ELEMENT_MODE_MOVABLE_LEFT;
  Interface_Draw(&play);
  assert(keyIconDraws == 3 && keyIconX == 68 && keyIconY == 112);
  assert(keyDigitDraws == 3 && keyDigitX == 84 && keyDigitY == 112);
  assert(keyLayoutRecords == 2 && keyLayoutX == 56 && keyLayoutY == 112);
  keyMode = HUD_EDITOR_ELEMENT_MODE_HIDDEN;
  Interface_Draw(&play);
  assert(keyIconDraws == 3 && keyDigitDraws == 3 && keyLayoutRecords == 2);

  CheckWalletIcon(&play);
  // The real Interface_Draw must retain the icon and digits (not merely execute
  // their draw functions) while discarding passive HUD and clock commands.
  enabled = hidden = 1;
  pickupCounter = hideWallet = 1;
  play.interfaceCtx.magicAlpha = 255;
  gSaveContext.save.saveInfo.playerData.rupees = 42;
  for (int shopping = 0; shopping < 2; ++shopping) {
    play.sceneId = shopping ? SCENE_8ITEMSHOP : SCENE_20SICHITAI2;
    gfx.overlay.p = overlay;
    Interface_Draw(&play);
    int iconsRetained = 0, digitsRetained = 0;
    for (Gfx *p = overlay; p < gfx.overlay.p; ++p) {
      iconsRetained += p->words.w0 == 0x72555045u;
      digitsRetained += p->words.w0 == 0x44494749u;
      assert(p->words.w0 != 0x12345678u);
    }
    assert(shopping ? iconsRetained == 1 && digitsRetained >= 2 : gfx.overlay.p == overlay);
    assert(UiVisibility_IsHidden());
  }
  puts("PASS hidden shop wallet retains only icon and digits; ordinary gameplay remains hidden");
  puts("PASS Banjo hides equipment icons in gameplay and keeps the pause equipment display");
  puts("PASS native rupee icon colors, editor layout, optional hiding and shop override");
  puts("PASS dungeon key strip uses the Keys editor position and visibility");
  puts("PASS complete MM Interface_Draw: Minimal conditions, True priority, "
       "story/photo retention, passive HUD/clock suppression, fade and restore");
}
