#pragma once

extern "C" {
#include "z64.h"

void Player_Action_35(Player* player, PlayState* play);
}

namespace MmSceneEntry {

inline bool RoomReady(const PlayState* play) {
    return play->roomCtx.status == 0 && play->roomCtx.curRoom.num >= 0 && play->roomCtx.curRoom.segment;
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

inline float ShopMarkerRevealOpacity(const PlayState* play, const Player* player) {
    // The normal return fade reveals the doorway while Player_InCsMode still
    // reports a transition. Match the underlying image's opacity in ImGui.
    if (play->transitionTrigger != TRANS_TRIGGER_END || gTransitionTileState != TRANS_TILE_OFF ||
        !HasUnscriptedEntry(play, player) || player->unk_AA5 == PLAYER_UNKAA5_5 ||
        ((player->stateFlags1 & PLAYER_STATE1_20000000) && !IsWalkingIn(play, player))) {
        return 0.f;
    }
    if (play->transitionMode == TRANS_MODE_INSTANCE_RUNNING && play->transitionCtx.fbdemoType == FBDEMO_FADE)
        return (255 - play->transitionCtx.instanceData.fade.color.a) / 255.f;
    if (play->transitionMode == TRANS_MODE_FILL_OUT && play->envCtx.fillScreen)
        return (255 - play->envCtx.screenFillColor[3]) / 255.f;
    return 0.f;
}

} // namespace MmSceneEntry
