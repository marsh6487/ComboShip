#include "SongEvents.h"
#include "EntranceTracker.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/Enhancements/Gameplay/SceneEntry.h"
#include "2s2h/ShipInit.hpp"
#include <libultraship/bridge/consolevariablebridge.h>
#include <string>

extern "C" {
#include "functions.h"
#include "variables.h"
}

#ifdef COMBO_BUILD
bool Combo_MmIsForeground(void);
#endif

namespace {
namespace SongMarkerHost {
constexpr char kCvar[] = "gSongEventMarkerMmWindow";
constexpr char kName[] = "MM Song Event Markers";
constexpr int kActorCategories[] = { ACTORCAT_BG, ACTORCAT_NPC, ACTORCAT_PROP, ACTORCAT_ITEMACTION };

bool IsForeground() {
#ifdef COMBO_BUILD
    return Combo_MmIsForeground();
#else
    return true;
#endif
}

bool IsEnabled() {
    return IS_RANDO && RANDO_SAVE_OPTIONS[RO_SHUFFLE_SONG_EVENTS];
}

bool RoomReady(const PlayState* play) {
    return MmSceneEntry::RoomReady(play);
}

bool AllowsWorldMarkerMessage(const PlayState* play) {
    return play->msgCtx.msgMode == MSGMODE_NONE || MmSceneEntry::IsPassiveLocationTitle(play);
}

bool IsEntranceWalk(const PlayState* play, const Player* player) {
    return MmSceneEntry::IsWalkingIn(play, player);
}

bool IsMirrored() {
    return CVarGetInteger("gModes.MirroredWorld.State", 0) != 0;
}

Actor* FirstActor(PlayState* play, int category) {
    return play->actorCtx.actorLists[category].first;
}

using Rando::SongEvents::MarkerSong;
} // namespace SongMarkerHost
} // namespace

namespace EntranceMarkerHost {
using MmSceneEntry::IsShopSceneRevealing;

static bool IsEnabled() {
#ifdef COMBO_BUILD
    return Rando::EntranceTracker::HasShuffledEntranceRoutes();
#else
    return false;
#endif
}

static std::string DestinationLabel(int32_t source) {
#ifdef COMBO_BUILD
    return Rando::EntranceTracker::DiscoveredShuffledEntranceDestination(source);
#else
    (void)source;
    return {};
#endif
}

#ifndef COMBO_BUILD
static bool IsShopDoorway(int32_t) {
    return false;
}

static int32_t ArrivalShopDoorway(const PlayState*, const Player*) {
    return -1;
}

template <typename Emit> void VisitAnchors(PlayState*, Player*, Emit&&) {
}
#endif
} // namespace EntranceMarkerHost

#ifdef COMBO_BUILD
#include "EntranceMarkerAnchors.inc"
#endif
#include "hud/SongEventMarkerWindow.inc"

static RegisterShipInitFunc songEventMarkerInit([]() {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawWorldEnd>(EnsureSongEventMarkerWindow);
});
