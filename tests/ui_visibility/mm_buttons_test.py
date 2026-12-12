#!/usr/bin/env python3
"""Execute MM's actual A/B Minimal-UI draw branches and contextual exceptions."""
from pathlib import Path
import os
import subprocess
import tempfile
from mm_draw_test import function

ROOT=Path(__file__).resolve().parents[2]
source=(ROOT/'mm/src/code/z_parameter.c').read_text()
player_source=(ROOT/'mm/src/overlays/actors/ovl_player_actor/z_player.c').read_text()
fixture=(ROOT/'tests/ui_visibility/mm_interface_fixture.c').read_text().split('/* PRODUCTION */')[0]
for name in ['Interface_DrawAButton','Interface_DrawBButtonIcons']:
    fixture=fixture.replace(function(fixture,name).strip(),'')
fixture += r'''
#include "mods/extended_equipment.h"
#include "mods/nei_save.h"
#include "hud/BanjoHudDraw.h"
static BanjoHudActions sBanjoHud;
BanjoHudActions BanjoMask_GetHudActions(const PlayState* play, const Player* player) { return sBanjoHud; }
static NeiSaveData swordSave;
NeiSaveData* Nei_Save(void) { return &swordSave; }
u16 ExtEquip_GetItemId(s16 type, u8 index) {
    assert(type == EQUIP_TYPE_SWORD && index >= 1 && index <= 3);
    return ITEM_EXT_SWORD_1 + index - 1;
}
static int itemIcons, ammo, actionLabels;
static TexturePtr lastActionLabel;
static s16 sAButtonDoActionTexScales[LANGUAGE_MAX] = {100,100,100,100,100};
static f32 sBButtonDoActionTextureScales[LANGUAGE_MAX] = {100,100,100,100,100};
static s16 sBButtonDoActionTextureScale;
static s16 sBButtonDoActionXPositions[LANGUAGE_MAX], sBButtonDoActionYPositions[LANGUAGE_MAX];
static unsigned char blastLabel;
static TexturePtr doActionTbl[DO_ACTION_MAX] = { [DO_ACTION_EXPLODE] = &blastLabel };
u8 MasterCycle_IsRiding(void) { return 0; }
#define PLAYER_ON_REAL_HORSE(player) (((player)->stateFlags1 & PLAYER_STATE1_800000) && !MasterCycle_IsRiding())
void Interface_DrawItemIconTexture(PlayState* play, TexturePtr tex, s16 button) { ++itemIcons; }
void Interface_DrawAmmoCount(PlayState* play, s16 button, s16 alpha) { ++ammo; }
void Interface_SetPerspectiveView(PlayState* play, s16 y1,s16 y2,s16 x1,s16 x2) {}
void Matrix_RotateXFApply(f32 x) {}
Gfx* Gfx_DrawTexQuad4b(Gfx* p, TexturePtr tex, s32 fmt,s16 w,s16 h,u16 point) {
    lastActionLabel = tex;
    ++actionLabels;
    return p+1;
}
u16 gEquipMasks[4];
u8 gEquipShifts[4];
u8 gPlayerFormItemRestrictions[PLAYER_FORM_MAX][114];
static int flightItemRequests, flowerLandings, iconLoads;
static s32 Player_ActionHandler_13(Player* player, PlayState* play) {
    ++flightItemRequests;
    return true;
}
static void func_80837134(PlayState* play, Player* player) {
    ++flowerLandings;
    player->actionFunc = NULL;
    player->stateFlags3 = 0;
}
s16 CutsceneManager_GetCurrentCsId(void) { return CS_ID_NONE; }
s32 Player_GetEnvironmentalHazard(PlayState* play) { return PLAYER_ENV_HAZARD_NONE; }
void Interface_LoadItemIconImpl(PlayState* play, u8 button) { ++iconLoads; }
'''
# Count the actual shadow-texture draw boundary rather than mirroring its branch.
fixture=fixture.replace(function(fixture,'Gfx_DrawTexQuadIA8').strip(),
                        'static int shadowCalls;\nGfx* Gfx_DrawTexQuadIA8(Gfx* p, TexturePtr tex, s16 w, s16 h, u16 point) { ++shadowCalls; return p+1; }')
action=function(player_source,'Player_Action_94')
# Exercise the live landing and pending-action dispatch before airborne movement.
fixture+=action[:action.index('    if ((this->actor.velocity.y > 0.0f)')]+ '}\n'
fixture+=function(player_source,'Player_IsDekuFlowerFlying')
inventory_source=(ROOT/'mm/src/code/z_inventory.c').read_text()
fixture+=function(inventory_source,'Inventory_GetEquippedBItem')
fixture+='#include "mods/items/helpers/sword_equip.h"\n'
fixture+=function(source,'Interface_RestoreStashedSword')
fixture+='\n'.join(function(source,name) for name in ['Interface_IsFullUi','Interface_GetBanjoHudActions',
                                                       'Interface_IsExtraMaskActionSwordItem',
                                                       'Interface_PlayerBActionReplacesItem',
                                                       'Interface_SetBButtonPlayerDoAction',
                                                       'Interface_DrawBButtonIcons','Interface_DrawAButton',
                                                       'Interface_UpdateDekuFlightBButton','Interface_UpdateButtonsPart2'])
fixture+=r'''
static void CheckBanjoHud(PlayState* play) {
    GraphicsContext* gfx = play->state.gfxCtx;
    InterfaceContext* hud = &play->interfaceCtx;
    static unsigned char nativeTalk, nativeOpen;
    sBanjoHud = (BanjoHudActions){ .active = true, .a = BANJO_HUD_JUMP, .b = BANJO_HUD_ROLL };
    hud->aAlpha = hud->bAlpha = 255;
    hud->aButtonDoAction = DO_ACTION_NONE;
    Interface_DrawAButton(play);
    assert(lastActionLabel == sBanjoHudJump);

    hud->aButtonDoAction = DO_ACTION_SPEAK;
    hud->doActionSegment[DO_ACTION_SEG_A].mainTex = &nativeTalk;
    Interface_DrawAButton(play);
    assert(lastActionLabel == &nativeTalk);
    hud->aButtonDoAction = DO_ACTION_OPEN;
    hud->doActionSegment[DO_ACTION_SEG_A].mainTex = &nativeOpen;
    Interface_DrawAButton(play);
    assert(lastActionLabel == &nativeOpen);

    // The action labels keep their slots in Minimal UI with the button art hidden.
    const int beforeMinimal = enabled;
    enabled = 0;
    sBanjoHud = (BanjoHudActions){ .active = true, .forwardEgg = true, .a = BANJO_HUD_BACKFLIP,
                                  .b = BANJO_HUD_TOSS_EGG };
    hud->aButtonDoAction = DO_ACTION_NONE;
    const int previousShadows = shadowCalls;
    Interface_DrawAButton(play);
    assert(lastActionLabel == sBanjoHudBackflip && shadowCalls == previousShadows);
    const int previousIcons = itemIcons;
    Gfx* start = gfx->overlay.p;
    const u8 bStatus = gSaveContext.buttonStatus[EQUIP_SLOT_B];
    gSaveContext.buttonStatus[EQUIP_SLOT_B] = BTN_DISABLED;
    Interface_DrawBButtonIcons(play);
    assert(itemIcons == previousIcons);
    gSaveContext.buttonStatus[EQUIP_SLOT_B] = bStatus;
    const void* expected[] = { sBanjoHudTossEgg, sBanjoHudForwardEgg };
    unsigned count = 0;
    for (Gfx* cmd = start; cmd < gfx->overlay.p; ++cmd) {
        if ((cmd->words.w0 >> 24) == G_SETTIMG) {
            assert(count < ARRAY_COUNT(expected) && (const void*)cmd->words.w1 == expected[count]);
            ++count;
        }
    }
    assert(count == ARRAY_COUNT(expected));

    sBanjoHud = (BanjoHudActions){ .active = true };
    const int previousLabels = actionLabels;
    Interface_DrawAButton(play);
    assert(actionLabels == previousLabels);
    start = gfx->overlay.p;
    Interface_DrawBButtonIcons(play);
    assert(itemIcons == previousIcons && gfx->overlay.p == start);
    enabled = beforeMinimal;
    sBanjoHud = (BanjoHudActions){ 0 };
}

static void CheckGreatFairySwordBlastLabel(PlayState* play, Player* player) {
    InterfaceContext* hud = &play->interfaceCtx;
    const ItemId previous = BUTTON_ITEM_EQUIP(CUR_FORM, EQUIP_SLOT_B);
    BUTTON_ITEM_EQUIP(CUR_FORM, EQUIP_SLOT_B) = ITEM_SWORD_GREAT_FAIRY;
    player->currentMask = PLAYER_MASK_BLAST;
    assert(Inventory_GetEquippedBItem() == ITEM_SWORD_GREAT_FAIRY);
    Interface_SetBButtonPlayerDoAction(play, DO_ACTION_EXPLODE);
    const int previousIcons = itemIcons;
    Gfx* start = play->state.gfxCtx->overlay.p;
    Interface_DrawBButtonIcons(play);
    unsigned labels = 0;
    for (Gfx* cmd = start; cmd < play->state.gfxCtx->overlay.p; ++cmd) {
        if ((cmd->words.w0 >> 24) == G_SETTIMG) {
            assert((const void*)cmd->words.w1 == &blastLabel);
            ++labels;
        }
    }
    assert(labels == 1 && itemIcons == previousIcons);
    assert(BUTTON_ITEM_EQUIP(CUR_FORM, EQUIP_SLOT_B) == ITEM_SWORD_GREAT_FAIRY);
    hud->bButtonPlayerDoActionActive = false;
    hud->bButtonPlayerDoAction = DO_ACTION_NONE;
    player->currentMask = PLAYER_MASK_NONE;
    Interface_DrawBButtonIcons(play);
    assert(itemIcons == previousIcons + 1);
    BUTTON_ITEM_EQUIP(CUR_FORM, EQUIP_SLOT_B) = previous;
}

static void CheckDekuFlower(PlayState* play, Player* player) {
    player->actor.id = ACTOR_PLAYER;
    player->transformation = gSaveContext.save.playerForm = PLAYER_FORM_DEKU;
    player->actionFunc = Player_Action_94;
    player->stateFlags3 = PLAYER_STATE3_2000 | PLAYER_STATE3_1000000;
    play->sceneId = SCENE_00KEIKOKU;
    play->activeCamId = CAM_ID_MAIN;
    play->pauseCtx.state = PAUSE_STATE_OFF;
    play->interfaceCtx.bButtonPlayerDoAction = DO_ACTION_SHOOT;
    play->interfaceCtx.bButtonPlayerDoActionActive = true;
    gPlayerFormItemRestrictions[PLAYER_FORM_DEKU][ITEM_OCARINA_OF_TIME] = true;
    SET_CUR_FORM_BTN_ITEM(EQUIP_SLOT_C_LEFT, ITEM_OCARINA_OF_TIME);
    DPAD_SET_CUR_FORM_BTN_ITEM(EQUIP_SLOT_D_RIGHT, ITEM_OCARINA_OF_TIME);
    BUTTON_ITEM_EQUIP(CUR_FORM, EQUIP_SLOT_B) = ITEM_FD;
    gSaveContext.save.saveInfo.inventory.items[SLOT_DEKU_NUT] = ITEM_DEKU_NUT;
    const int originalIcons = itemIcons;

    Player_Action_94(player, play);
    assert(flightItemRequests == 1 && flowerLandings == 0);
    Interface_UpdateButtonsPart2(play);
    Interface_DrawBButtonIcons(play);
    assert(itemIcons == originalIcons + 1 && iconLoads == 1);
    assert(BUTTON_ITEM_EQUIP(CUR_FORM, EQUIP_SLOT_B) == ITEM_DEKU_NUT);
    assert(gSaveContext.buttonStatus[EQUIP_SLOT_B] == BTN_ENABLED);
    assert(gSaveContext.buttonStatus[EQUIP_SLOT_C_LEFT] == BTN_DISABLED);
    assert(gSaveContext.shipSaveContext.dpad.status[EQUIP_SLOT_D_RIGHT] == BTN_DISABLED);

    // Simulate ground contact before the player action has had an update.
    player->actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    Interface_UpdateButtonsPart2(play);
    play->interfaceCtx.bButtonPlayerDoActionActive = false;
    Interface_DrawBButtonIcons(play);
    assert(itemIcons == originalIcons + 1 && iconLoads == 2);
    assert(BUTTON_ITEM_EQUIP(CUR_FORM, EQUIP_SLOT_B) == ITEM_FD);
    assert(gSaveContext.buttonStatus[EQUIP_SLOT_B] == BTN_DISABLED);
    assert(gSaveContext.buttonStatus[EQUIP_SLOT_C_LEFT] == BTN_ENABLED);
    assert(gSaveContext.shipSaveContext.dpad.status[EQUIP_SLOT_D_RIGHT] == BTN_ENABLED);
    assert(gSaveContext.hudVisibility == HUD_VISIBILITY_ALL);
    Player_Action_94(player, play);
    assert(flightItemRequests == 1 && flowerLandings == 1);

    // Magic unlocks ground bubbles, but the playground still controls C/D visibility.
    gSaveContext.save.saveInfo.playerData.isMagicAcquired = true;
    Interface_UpdateButtonsPart2(play);
    assert(BUTTON_ITEM_EQUIP(CUR_FORM, EQUIP_SLOT_B) == ITEM_DEKU_NUT);
    assert(gSaveContext.buttonStatus[EQUIP_SLOT_B] == BTN_ENABLED);
    gSaveContext.eventInf[EVENTINF_34 >> 4] |= 1 << (EVENTINF_34 & 0xF);
    Interface_UpdateButtonsPart2(play);
    assert(gSaveContext.hudVisibility == HUD_VISIBILITY_A_B_MINIMAP);
    assert(gSaveContext.buttonStatus[EQUIP_SLOT_C_LEFT] == BTN_DISABLED);
    assert(gSaveContext.shipSaveContext.dpad.status[EQUIP_SLOT_D_RIGHT] == BTN_DISABLED);
}

static void CheckStashedSwordOnArrival(PlayState* play, Player* player) {
    memset(&gSaveContext, 0, sizeof(gSaveContext));
    memset(play, 0, sizeof(*play));
    memset(player, 0, sizeof(*player));
    play->actorCtx.actorLists[ACTORCAT_PLAYER].first = &player->actor;
    gSaveContext.save.playerForm = player->transformation = PLAYER_FORM_HUMAN;
    gEquipMasks[EQUIP_TYPE_SWORD] = 0xF;

    const u8 swords[] = { ITEM_SWORD_KOKIRI, ITEM_SWORD_RAZOR, ITEM_SWORD_GILDED, ITEM_SWORD_MASTER,
                         ITEM_SWORD_BGS, ITEM_SWORD_GREAT_FAIRY, ITEM_SWORD_KNIFE };
    const u8 tiers[] = { EQUIP_VALUE_SWORD_KOKIRI, EQUIP_VALUE_SWORD_RAZOR, EQUIP_VALUE_SWORD_GILDED,
                         EQUIP_VALUE_SWORD_GILDED, EQUIP_VALUE_SWORD_NONE, EQUIP_VALUE_SWORD_NONE,
                         EQUIP_VALUE_SWORD_NONE };
    for (size_t i = 0; i < ARRAY_COUNT(swords); ++i) {
        gSaveContext.save.saveInfo.equips.equipment = tiers[i];
        // The mounted HUD stores B in buttonStatus and uses an empty B when Link has no bow.
        CUR_FORM_EQUIP(EQUIP_SLOT_B) = ITEM_NONE;
        gSaveContext.buttonStatus[EQUIP_SLOT_B] = swords[i];
        const int before = iconLoads;
        Interface_UpdateButtonsPart2(play);
        assert(CUR_FORM_EQUIP(EQUIP_SLOT_B) == swords[i]);
        assert(gSaveContext.buttonStatus[EQUIP_SLOT_B] == BTN_ENABLED && iconLoads == before + 1);
        Interface_UpdateButtonsPart2(play);
        assert(iconLoads == before + 1);
    }

    gSaveContext.save.saveInfo.equips.equipment = EQUIP_VALUE_SWORD_RAZOR;
    CUR_FORM_EQUIP(EQUIP_SLOT_B) = ITEM_BOW;
    gSaveContext.buttonStatus[EQUIP_SLOT_B] = ITEM_SWORD_RAZOR;
    play->interfaceCtx.restrictions.bButton = 1;
    Interface_UpdateButtonsPart2(play);
    assert(CUR_FORM_EQUIP(EQUIP_SLOT_B) == ITEM_SWORD_RAZOR);
    assert(gSaveContext.buttonStatus[EQUIP_SLOT_B] == BTN_DISABLED);

    play->interfaceCtx.restrictions.bButton = 0;
    gSaveContext.save.saveInfo.equips.equipment = EQUIP_VALUE_SWORD_NONE;
    CUR_FORM_EQUIP(EQUIP_SLOT_B) = ITEM_NONE;
    gSaveContext.buttonStatus[EQUIP_SLOT_B] = ITEM_SWORD_KOKIRI;
    Interface_UpdateButtonsPart2(play);
    assert(CUR_FORM_EQUIP(EQUIP_SLOT_B) == ITEM_NONE);
    assert(gSaveContext.buttonStatus[EQUIP_SLOT_B] == BTN_DISABLED);

    swordSave.extEquipSword = 2;
    gSaveContext.buttonStatus[EQUIP_SLOT_B] = ITEM_EXT_SWORD_2;
    Interface_UpdateButtonsPart2(play);
    assert(CUR_FORM_EQUIP(EQUIP_SLOT_B) == ITEM_EXT_SWORD_2);
    assert(gSaveContext.buttonStatus[EQUIP_SLOT_B] == BTN_ENABLED);

    swordSave.extEquipSword = 0;
    gSaveContext.save.playerForm = player->transformation = PLAYER_FORM_ZORA;
    CUR_FORM_EQUIP(EQUIP_SLOT_B) = ITEM_NONE;
    gSaveContext.buttonStatus[EQUIP_SLOT_B] = ITEM_SWORD_BGS;
    Interface_UpdateButtonsPart2(play);
    assert(CUR_FORM_EQUIP(EQUIP_SLOT_B) == ITEM_NONE);
}

int main(void) {
 GraphicsContext gfx={0}; PlayState play={0}; Player player={0};
 ActionLabel labels[2]={0}; char* icons[4]={0};
 play.state.gfxCtx=&gfx; play.actorCtx.actorLists[ACTORCAT_PLAYER].first=&player.actor;
 play.interfaceCtx.actionVtx=vertices; play.interfaceCtx.doActionSegment=labels; play.interfaceCtx.iconItemSegment=icons;
 player.transformation=PLAYER_FORM_HUMAN; gSaveContext.save.playerForm=PLAYER_FORM_HUMAN;
 BUTTON_ITEM_EQUIP(CUR_FORM,EQUIP_SLOT_B)=ITEM_SWORD_KOKIRI;
 gfx.work.p=work; gfx.polyOpa.p=buffer; gfx.polyXlu.p=xlu; gfx.overlay.p=overlay; gfx.debug.p=debug;
 minimal=1; R_MINIMAP_DISABLED=1;
 Interface_DrawAButton(&play); assert(shadowCalls==0 && actionLabels==1);
 Interface_DrawBButtonIcons(&play); assert(itemIcons==0);
 player.stateFlags1|=PLAYER_STATE1_800000;
 Interface_DrawBButtonIcons(&play); assert(itemIcons==1 && ammo==1);
 player.stateFlags1=0;
 play.bButtonAmmoPlusOne=3;
 Interface_DrawBButtonIcons(&play); assert(itemIcons==2);
 play.bButtonAmmoPlusOne=0;
 enabled=1;
 Interface_DrawAButton(&play); assert(shadowCalls==1 && actionLabels==2);
 Interface_DrawBButtonIcons(&play); assert(itemIcons==3);
 CheckBanjoHud(&play);
 CheckGreatFairySwordBlastLabel(&play, &player);
 const int previousShadows = shadowCalls, previousLabels = actionLabels;
 enabled=0; play.pauseCtx.state=PAUSE_STATE_MAIN;
 Interface_DrawAButton(&play); assert(shadowCalls==previousShadows + 1 && actionLabels==previousLabels + 1);
 CheckDekuFlower(&play, &player);
 CheckStashedSwordOnArrival(&play, &player);
 puts("PASS native MM Minimal A/B draws, Banjo hints, Talk/Open, Deku controls and stashed sword recovery");
}
'''
with tempfile.TemporaryDirectory(prefix='mm-ui-buttons-') as directory:
    path=Path(directory)/'test.c';path.write_text(fixture);binary=Path(directory)/'test'
    command=['cc','-std=gnu11','-g','-w','-DF3DEX_GBI_2','-DCONTROLLERBUTTONS_T=uint32_t',
             '-DLOG_LEVEL_GAME_PRINTS=0','-Wno-int-conversion','-Wno-incompatible-pointer-types',
             '-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',
             *['-I'+str(ROOT/p) for p in ['mm/include','mm/include/PR','mm/src','mm/assets','mm',
                                        'mm/2s2h','libultraship/include','combo','.']],str(path),'-lm','-o',str(binary)]
    result=subprocess.run(command,capture_output=True,text=True)
    if result.returncode:
        print('\n'.join(line for line in result.stderr.splitlines() if 'error:' in line or 'undefined reference' in line))
        result.check_returncode()
    subprocess.run([str(binary)],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
