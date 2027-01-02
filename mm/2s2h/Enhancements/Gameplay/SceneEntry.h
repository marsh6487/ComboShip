#pragma once

extern "C" {
#include "z64.h"

void Player_Action_35(Player* player, PlayState* play);
}

namespace MmSceneEntry {

inline bool RoomReady(const PlayState* play) {
    return play->roomCtx.status == 0 && play->roomCtx.curRoom.num >= 0 && play->roomCtx.curRoom.segment;
}

// The location banner is a passive message, unlike dialogue and the
// day/dawn/night or telescope sequences that use the same five modes.
inline bool IsPassiveLocationTitle(const PlayState* play) {
    const auto mode = play->msgCtx.msgMode;
    const auto textId = play->msgCtx.currentTextId;
    return mode >= MSGMODE_SCENE_TITLE_CARD_FADE_IN_BACKGROUND &&
           mode <= MSGMODE_SCENE_TITLE_CARD_FADE_OUT_BACKGROUND && !(textId >= 0x1BB2 && textId <= 0x1BB6) &&
           !(play->actorCtx.flags & ACTORCTX_FLAG_TELESCOPE_ON);
}

inline bool HasUnscriptedEntry(const PlayState* play, const Player* player) {
    constexpr u32 blockingFlags = PLAYER_STATE1_DEAD | PLAYER_STATE1_200 | PLAYER_STATE1_1;
    return player->csAction == PLAYER_CSACTION_NONE && !(player->stateFlags1 & blockingFlags) &&
           !(player->stateFlags3 & PLAYER_STATE3_FLYING_WITH_HOOKSHOT) && !play->actorCtx.isOverrideInputOn;
}

inline bool IsWalkingIn(const PlayState* play, const Player* player) {
    // Start modes D/E/F use action 35 with a negative counter. The same
    // action also drives doors and ladders, which must stay blocked.
    return player->actionFunc == Player_Action_35 && player->av2.actionVar2 < 0 && player->unk_397 != 4 &&
           HasUnscriptedEntry(play, player);
}

// Only tagged non-modal startup rewards may use the passive title exception.
inline bool CanDeliverStartingReward(const PlayState* play, const Player* player) {
    return play->state.running && gSaveContext.gameMode == GAMEMODE_NORMAL && RoomReady(play) &&
           play->transitionTrigger == TRANS_TRIGGER_OFF && play->transitionMode == TRANS_MODE_OFF &&
           play->csCtx.state == CS_STATE_IDLE && play->pauseCtx.state == 0 &&
           play->gameOverCtx.state == GAMEOVER_INACTIVE && !play->soaringCsOrSoTCsPlaying &&
           player->unk_AA5 != PLAYER_UNKAA5_5 && HasUnscriptedEntry(play, player);
}

inline bool CanShowShopArrival(const PlayState* play, const Player* player) {
    return play->transitionTrigger == TRANS_TRIGGER_END && gTransitionTileState == TRANS_TILE_OFF &&
           HasUnscriptedEntry(play, player) && player->unk_AA5 != PLAYER_UNKAA5_5 &&
           (!(player->stateFlags1 & PLAYER_STATE1_20000000) || IsWalkingIn(play, player));
}

inline bool IsShopSceneRevealing(const PlayState* play, const Player* player) {
    if (!CanShowShopArrival(play, player)) {
        return false;
    }
    if (play->transitionMode == TRANS_MODE_INSTANCE_RUNNING && play->transitionCtx.fbdemoType == FBDEMO_FADE) {
        return play->transitionCtx.instanceData.fade.color.a < 255;
    }
    return play->transitionMode == TRANS_MODE_FILL_OUT && play->envCtx.fillScreen &&
           play->envCtx.screenFillColor[3] < 255;
}

} // namespace MmSceneEntry
