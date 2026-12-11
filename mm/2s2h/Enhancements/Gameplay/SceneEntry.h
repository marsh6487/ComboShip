#pragma once

extern "C" {
#include "z64.h"

void Player_Action_35(Player* player, PlayState* play);
}

namespace MmSceneEntry {

inline bool RoomReady(const PlayState* play) {
    return play->roomCtx.status == 0 && play->roomCtx.curRoom.num >= 0 && play->roomCtx.curRoom.segment;
}

inline bool IsWalkingIn(const PlayState* play, const Player* player) {
    // Start modes D/E/F use action 35 with a negative counter. The same
    // action also drives doors and ladders, which must stay blocked.
    constexpr u32 otherBlockingStates = PLAYER_STATE1_DEAD | PLAYER_STATE1_200 | PLAYER_STATE1_1;
    return player->actionFunc == Player_Action_35 && player->av2.actionVar2 < 0 && player->unk_397 != 4 &&
           player->csAction == PLAYER_CSACTION_NONE && !(player->stateFlags1 & otherBlockingStates) &&
           !(player->stateFlags3 & PLAYER_STATE3_FLYING_WITH_HOOKSHOT) && !play->actorCtx.isOverrideInputOn;
}

} // namespace MmSceneEntry
