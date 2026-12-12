#include "combo/actors/TradingPostShopkeeper.h"
#include "combo/audio/TradingPostVoice.h"
#include <assert.h>
#include <stdio.h>

static TradingPostShopkeeperModel fittedModel;
static bool altAssets = true;
static int lastCue = -1;
static int cueCount;

bool ResourceMgr_IsAltAssetsEnabled(void) {
    return altAssets;
}

static void CaptureCue(MMTradingPostVoiceCue cue) {
    lastCue = cue;
    cueCount++;
}

#ifdef SHOPKEEPER_VOICE_OOT
#include "soh/src/overlays/actors/ovl_En_Ossan/z_en_ossan.h"

#undef osSyncPrintf
#define osSyncPrintf(...) ((void)0)

void SOHTradingPostVoice_Play(MMTradingPostVoiceCue cue) {
    CaptureCue(cue);
}

u32 Actor_ProcessTalkRequest(Actor* actor, PlayState* play) {
    return true;
}

s32 Actor_OfferTalk(Actor* actor, PlayState* play, f32 range) {
    return false;
}

void Play_SetShopBrowsingViewpoint(PlayState* play) {}
void EnOssan_SetStateStartShopping(PlayState* play, EnOssan* shopkeeper, u8 skipHello) {}

#include "shopkeeper_voice_actor.inc"

int main(void) {
    static PlayState play;
    Player player = { 0 };
    EnOssan shopkeeper = { 0 };
    shopkeeper.fittedShopkeeper = &fittedModel;

    play.sceneNum = SCENE_BAZAAR;
    shopkeeper.actor.params = OSSAN_TYPE_BAZAAR;
    assert(EnOssan_IsPurahRole(&shopkeeper, &play));
    EnOssan_State_Idle(&shopkeeper, &play, &player);
    assert(lastCue == MM_TRADING_POST_PURAH_GREETING && cueCount == 1);

    shopkeeper.actor.params = OSSAN_TYPE_ADULT;
    assert(EnOssan_IsPurahRole(&shopkeeper, &play));
    EnOssan_PlayPurahVoice(&shopkeeper, &play, MM_TRADING_POST_PURAH_ASK_CONTINUE);
    assert(lastCue == MM_TRADING_POST_PURAH_ASK_CONTINUE && cueCount == 2);
    EnOssan_PlayPurahVoice(&shopkeeper, &play, MM_TRADING_POST_PURAH_CONTINUE);
    assert(lastCue == MM_TRADING_POST_PURAH_CONTINUE && cueCount == 3);
    EnOssan_PlayPurahVoice(&shopkeeper, &play, MM_TRADING_POST_PURAH_LEAVE);
    assert(lastCue == MM_TRADING_POST_PURAH_LEAVE && cueCount == 4);

    play.sceneNum = SCENE_POTION_SHOP_MARKET;
    shopkeeper.actor.params = OSSAN_TYPE_MARKET_POTION;
    assert(EnOssan_IsIreneRole(&shopkeeper, &play));
    EnOssan_State_Idle(&shopkeeper, &play, &player);
    assert(lastCue == MM_TRADING_POST_IRENE_GREETING && cueCount == 5);
    play.sceneNum = SCENE_POTION_SHOP_KAKARIKO;
    shopkeeper.actor.params = OSSAN_TYPE_KAKARIKO_POTION;
    assert(EnOssan_IsIreneRole(&shopkeeper, &play));
    EnOssan_State_Idle(&shopkeeper, &play, &player);
    assert(lastCue == MM_TRADING_POST_IRENE_GREETING && cueCount == 6);

    EnOssan_PlayPurahVoice(&shopkeeper, &play, MM_TRADING_POST_PURAH_CONTINUE);
    altAssets = false;
    EnOssan_State_Idle(&shopkeeper, &play, &player);
    altAssets = true;
    shopkeeper.fittedShopkeeper = NULL;
    EnOssan_State_Idle(&shopkeeper, &play, &player);
    assert(cueCount == 6 && player.stateFlags2 & PLAYER_STATE2_DISABLE_DRAW);
    puts("PASS OoT Bazaar and Potion Shop greeting, cue and native fallback routing");
}
#else
#include "mm/src/overlays/actors/ovl_En_Fsn/z_en_fsn.h"
#include "mm/src/overlays/actors/ovl_En_Ossan/z_en_ossan.h"
#include "black_market_shop_adapter.h"

static const ComboBlackMarketShopAdapter* EnOssan_GetShopAdapter(EnOssan* actor, PlayState* play) {
    return NULL;
}

SaveContext gSaveContext;
static int lastText;
static int notebookEvents;
static unsigned nativeSfxCount;
static u16 lastNativeSfx;
static int talkOffers;
static int queuedCutscene;

void MMTradingPostVoice_Play(MMTradingPostVoiceCue cue) {
    CaptureCue(cue);
}

void Audio_PlaySfx(u16 sfxId) {
    ++nativeSfxCount;
    lastNativeSfx = sfxId;
}

void Message_StartTextbox(PlayState* play, u16 textId, Actor* actor) {
    lastText = textId;
}

void Message_BombersNotebookQueueEvent(PlayState* play, u8 event) {
    assert(event == BOMBERS_NOTEBOOK_EVENT_MET_CURIOSITY_SHOP_MAN);
    notebookEvents++;
}

s32 Actor_OfferTalk(Actor* actor, PlayState* play, f32 radius) {
    talkOffers++;
    return true;
}

s16 Animation_GetLastFrame(void* animation) { return 30; }
s32 SubS_ChangeAnimationByInfoS(SkelAnime* skel, AnimationInfoS* info, s32 index) { return true; }
s16 CutsceneManager_GetCurrentCsId(void) { return CS_ID_NONE; }
s16 CutsceneManager_Stop(s16 csId) { return csId; }
void CutsceneManager_Queue(s16 csId) { queuedCutscene = csId; }
PlayerMask Player_GetMask(PlayState* play) { return PLAYER_MASK_NONE; }
void EnFsn_Haggle(EnFsn* shopkeeper, PlayState* play) {}
void EnFsn_BeginInteraction(EnFsn* shopkeeper, PlayState* play) {}

#include "shopkeeper_voice_actor.inc"

int main(void) {
    static PlayState play;
    EnFsn shopkeeper = { 0 };
    Actor otherSpeaker = { .id = ACTOR_EN_OSSAN };
    play.sceneId = SCENE_AYASHIISHOP;
    shopkeeper.actor.id = ACTOR_EN_FSN;
    shopkeeper.purahModel = &fittedModel;
    play.msgCtx.talkActor = &shopkeeper.actor;
    EnFsn_PlayPurahVoice(&shopkeeper, &play, MM_TRADING_POST_PURAH_GREETING);
    assert(lastCue == MM_TRADING_POST_PURAH_GREETING && cueCount == 1);
    Message_PlayTextboxSfx(&play, NA_SE_VO_FPVO00);
    Message_PlayTextboxSfx(&play, NA_SE_VO_FPVO01);
    Message_PlayTextboxSfx(&play, NA_SE_EV_HANKO);
    Message_PlayTextboxSfx(&play, NA_SE_EN_WIZ_LAUGH);
    assert(nativeSfxCount == 0 && cueCount == 1);
    Message_PlayTextboxSfx(&play, NA_SE_SY_CURSOR);
    assert(nativeSfxCount == 1 && lastNativeSfx == NA_SE_SY_CURSOR);

    gSaveContext.save.day = 3;
    assert(!EnFsn_CancelPurahPrompt(&shopkeeper, &play));
    CONTROLLER1(&play.state)->press.button = BTN_B;
    assert(EnFsn_CancelPurahPrompt(&shopkeeper, &play));
    assert(lastCue == MM_TRADING_POST_PURAH_LEAVE && cueCount == 2);
    assert(lastText == 0x29DF && notebookEvents == 1);

    shopkeeper.actor.params = 1;
    assert(!EnFsn_CancelPurahPrompt(&shopkeeper, &play));
    Message_PlayTextboxSfx(&play, NA_SE_VO_FPVO00);
    assert(nativeSfxCount == 2 && lastNativeSfx == NA_SE_VO_FPVO00);
    shopkeeper.actor.params = 0;
    altAssets = false;
    assert(!EnFsn_CancelPurahPrompt(&shopkeeper, &play));
    Message_PlayTextboxSfx(&play, NA_SE_VO_FPVO01);
    assert(nativeSfxCount == 3 && lastNativeSfx == NA_SE_VO_FPVO01);
    altAssets = true;
    play.msgCtx.talkActor = &otherSpeaker;
    Message_PlayTextboxSfx(&play, NA_SE_VO_FPVO00);
    assert(nativeSfxCount == 4 && lastNativeSfx == NA_SE_VO_FPVO00);
    play.msgCtx.talkActor = NULL;
    Message_PlayTextboxSfx(&play, NA_SE_VO_FPVO01);
    assert(nativeSfxCount == 5 && lastNativeSfx == NA_SE_VO_FPVO01);
    play.msgCtx.talkActor = &shopkeeper.actor;
    play.sceneId = SCENE_8ITEMSHOP;
    Message_PlayTextboxSfx(&play, NA_SE_VO_FPVO00);
    assert(nativeSfxCount == 6 && lastNativeSfx == NA_SE_VO_FPVO00);
    play.sceneId = SCENE_AYASHIISHOP;
    shopkeeper.purahModel = NULL;
    assert(!EnFsn_CancelPurahPrompt(&shopkeeper, &play));
    Message_PlayTextboxSfx(&play, NA_SE_VO_FPVO01);
    assert(nativeSfxCount == 7 && lastNativeSfx == NA_SE_VO_FPVO01);
    gSaveContext.save.day = 1;
    EnFsn_ShowExitText(&shopkeeper, &play);
    assert(cueCount == 2 && lastText == 0x29D1 && notebookEvents == 2);

    EnOssan trader = { .actor = { .id = ACTOR_EN_OSSAN, .params = ENOSSAN_CURIOSITY_SHOP_MAN },
                       .tradingPostModel = &fittedModel };
    play.sceneId = SCENE_8ITEMSHOP;
    play.msgCtx.talkActor = &trader.actor;
    Message_PlayTextboxSfx(&play, NA_SE_VO_FPVO00);
    Message_PlayTextboxSfx(&play, NA_SE_EN_WIZ_LAUGH);
    Message_PlayTextboxSfx(&play, NA_SE_EV_HANKO);
    assert(nativeSfxCount == 7);
    Message_PlayTextboxSfx(&play, NA_SE_SY_CURSOR);
    assert(nativeSfxCount == 8);
    trader.actor.params = ENOSSAN_PART_TIME_WORKER;
    Message_PlayTextboxSfx(&play, NA_SE_VO_FPVO00);
    assert(nativeSfxCount == 9);

    Player player = { 0 };
    player.actor.world.pos = (Vec3f){ 0.0f, 1.0f, -30.0f };
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    play.sceneId = SCENE_AYASHIISHOP;
    shopkeeper.animIndex = FSN_ANIM_HANDS_ON_COUNTER_START;
    shopkeeper.skelAnime.curFrame = 5.0f;
    shopkeeper.lookToShopkeeperCsId = 7;
    EnFsn_Idle(&shopkeeper, &play);
    assert(shopkeeper.animIndex == FSN_ANIM_HANDS_ON_COUNTER_START && talkOffers == 0);

    shopkeeper.purahModel = &fittedModel;
    const int cuesBeforeTalk = cueCount;
    EnFsn_Idle(&shopkeeper, &play);
    assert(shopkeeper.animIndex == FSN_ANIM_HANDS_ON_COUNTER_LOOP && talkOffers == 1);
    assert(cueCount == cuesBeforeTalk);
    shopkeeper.actor.flags |= ACTOR_FLAG_TALK;
    EnFsn_Idle(&shopkeeper, &play);
    assert(cueCount == cuesBeforeTalk + 1 && lastCue == MM_TRADING_POST_PURAH_GREETING && lastText == 0x29CC);
    assert(shopkeeper.cutsceneState == ENFSN_CUTSCENESTATE_WAITING && queuedCutscene == 7);
    assert(shopkeeper.actionFunc == EnFsn_BeginInteraction && !(shopkeeper.actor.flags & ACTOR_FLAG_TALK));
    puts("PASS both MM Purah shop actors filter stock textbox voices and preserve shop UI sounds");
    puts("PASS Curiosity Shop Purah offers Talk during the native entry animation and greets on acceptance");
}
#endif
