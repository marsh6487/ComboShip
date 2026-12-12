#include "global.h"
#include "2s2h/CustomItem/CustomItem.h"
#include "2s2h/Enhancements/Gameplay/SceneEntry.h"
#include "vanilla/ComboVanillaRewards.h"
#include "mods/items/helpers/equip_helper.h"
#include "2s2h/resource/type/Scene.h"
#include "2s2h/resource/type/scenecommand/SetAlternateHeaders.h"
#include "2s2h/resource/type/scenecommand/SetEntranceList.h"
#include "2s2h/resource/type/scenecommand/SetStartPositionList.h"
#include <array>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
// Resource ownership/lifetime is a service boundary; scene and command data
// use the actual engine classes and their native implementations below.
namespace Ship {
IResource::IResource(std::shared_ptr<ResourceInitData> data) : mInitData(std::move(data)) {
}
IResource::~IResource() = default;
} // namespace Ship
SaveContext gSaveContext{};
PlayState* gPlayState;
GameState* gGameState;
static bool vanilla = true;
static bool Combo_IsVanilla() {
    return vanilla;
}
static bool blocked;
extern "C" u8 ItemInput_IsBlocked(Player*, PlayState*) {
    return blocked;
}
static ActorEntry anchor{};
static bool missingAnchor, missingFloor, dynamicFloor, steep, exitFloor, submerged, wall, narrowFloor;
static CollisionPoly floorPoly{};
extern "C" f32 BgCheck_EntityRaycastFloor5_3(PlayState*, CollisionContext*, CollisionPoly** poly, s32* bg, Actor*,
                                             Vec3f* point) {
    const bool missing = missingFloor || (narrowFloor && std::abs(point->x - anchor.pos.x) > 24.0f);
    *poly = missing ? nullptr : &floorPoly;
    *bg = dynamicFloor ? 1 : BGCHECK_SCENE;
    floorPoly.normal.y = steep ? 10000 : 32767;
    return missing ? BGCHECK_Y_MIN : anchor.pos.y;
}
extern "C" u32 SurfaceType_GetSceneExitIndex(CollisionContext*, CollisionPoly*, s32) {
    return exitFloor;
}
extern "C" s32 WaterBox_GetSurface1_2(PlayState*, CollisionContext*, f32, f32, f32* height, WaterBox**) {
    *height = anchor.pos.y + 1;
    return submerged;
}
extern "C" s32 BgCheck_EntityLineTest1(CollisionContext*, Vec3f*, Vec3f*, Vec3f*, CollisionPoly**, s32, s32, s32, s32,
                                       s32*) {
    return wall;
}
constexpr float kAngle = 6.28318530718f / 65536.0f;
/* BINDINGS */
/* PRODUCTION_FUNCTIONS */
/* NATIVE_SPAWN_YAW */

using namespace ComboVanilla;
static EnItem00 summerActor{};
static unsigned summerAttempts;
static bool summerSpawnAllowed = true;

static bool Combo_IsCombinedGame() {
    return true;
}

static bool Owns(const Reward& reward) {
    return reward.kind != RewardKind::Season || reward.payload != 1;
}

static void GiveWorldSeason(Actor*, PlayState*) {}
static void DrawWorldSeason(Actor*, PlayState*) {}
static void UpdateWorldSeason(Actor*, PlayState*) {}

EnItem00* CustomItem::Spawn(f32 x, f32 y, f32 z, s16, s16 flags, s16 reward, ActorFunc, ActorFunc) {
    ++summerAttempts;
    if (!summerSpawnAllowed) {
        return nullptr;
    }
    summerActor.actor.world.pos = { x, y, z };
    summerActor.actor.home.rot.x = flags;
    summerActor.actor.home.rot.z = reward;
    auto& list = gPlayState->actorCtx.actorLists[ACTORCAT_MISC];
    summerActor.actor.next = list.first;
    list.first = &summerActor.actor;
    return &summerActor;
}

/* WORLD_SEASON_SPAWN */


int main() {
    PlayState play{};
    Player player{};
    gPlayState = &play;
    gGameState = &play.state;
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    play.state.running = 1;
    player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    gSaveContext.fileNum = 0;
    gSaveContext.save.saveInfo.playerData.threeDayResetCount = 1;
    assert(Safe(&play));
    gSaveContext.save.saveInfo.playerData.threeDayResetCount = 0;
    gSaveContext.save.playerForm = PLAYER_FORM_DEKU;
    assert(!Safe(&play));
    assert(Safe(&play, true));
    vanilla = false;
    gSaveContext.save.shipSaveInfo.saveType = SAVETYPE_RANDO;
    assert(!Safe(&play));
    assert(Safe(&play, true));
    gSaveContext.fileNum = 0xFF;
    assert(!Safe(&play, true));
    gSaveContext.fileNum = 0;
    gSaveContext.save.saveInfo.playerData.threeDayResetCount = 1;
    vanilla = true;
    blocked = true;
    assert(!Safe(&play));
    blocked = false;
    player.actor.bgCheckFlags = 0;
    assert(!Safe(&play));
    player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    player.stateFlags1 |= PLAYER_STATE1_DEAD;
    assert(!Safe(&play));
    player.stateFlags1 = 0;
    play.transitionTrigger = TRANS_TRIGGER_START;
    assert(!Safe(&play));
    play.transitionTrigger = TRANS_TRIGGER_OFF;
    play.pauseCtx.state = 1;
    assert(!Safe(&play));
    play.pauseCtx.state = 0;
    play.csCtx.state = CS_STATE_RUN;
    assert(!Safe(&play));
    play.csCtx.state = CS_STATE_IDLE;
    gSaveContext.timerStates[0] = TIMER_STATE_COUNTING;
    assert(!Safe(&play));
    gSaveContext.timerStates[0] = TIMER_STATE_OFF;
    auto scene = std::make_shared<SOH::Scene>();
    auto starts = std::make_shared<SOH::SetStartPositionList>(nullptr);
    auto entrances = std::make_shared<SOH::SetEntranceList>(nullptr);
    starts->cmdId = SOH::SceneCommandID::SetStartPositionList;
    entrances->cmdId = SOH::SceneCommandID::SetEntranceList;
    scene->commands = { entrances, starts };
    starts->startPositions.resize(1);
    play.sceneSegment = scene.get();
    for (const auto& binding : kBindings) {
        entrances->entrances.resize(binding.entrance + 1);
        entrances->entrances[binding.entrance] = { 0, static_cast<u8>(binding.room) };
        for (unsigned degrees : { 0u, 90u, 180u, 270u }) {
            for (unsigned cutscene : { 0u, 1u, 55u, 127u }) {
                anchor.pos = { 1000, 20, 2000 };
                starts->startPositions[0] = { ACTOR_PLAYER,
                                              anchor.pos,
                                              { 0, static_cast<s16>((degrees << 7) | cutscene), 0 },
                                              PLAYER_PARAMS(0xFF, PLAYER_START_MODE_E) };
                const auto unmodified = starts->startPositions[0];
                Vec3f first{}, second{}, season{};
                assert(Placement(&play, binding, 0, first));
                assert(Placement(&play, binding, 1, second));
                assert(PlaceWorldSeason(&play, binding, season));
                ActorEntry nativeEntry{};
                assert(NativeAnchor(&play, binding, nativeEntry));
                const float angle = NativeSpawnYaw(&nativeEntry) * kAngle;
                const float expectedX = 1000 + binding.right * std::cos(angle) + binding.forward * std::sin(angle);
                const float expectedZ = 2000 - binding.right * std::sin(angle) + binding.forward * std::cos(angle);
                assert(std::abs(first.x - expectedX) < .01f && std::abs(first.z - expectedZ) < .01f);
                assert(std::memcmp(&unmodified, &starts->startPositions[0], sizeof(unmodified)) == 0);
                const float distance = std::hypot(first.x - anchor.pos.x, first.z - anchor.pos.z);
                assert(std::abs(distance - std::hypot(binding.right, binding.forward)) < .01f);
                assert(std::abs(std::hypot(second.x - first.x, second.z - first.z) - 80) < .01f);
                assert(std::abs(std::hypot(season.x - first.x, season.z - first.z) - 2 * std::abs(binding.right)) < .01f);
                assert(first.y == 20 && second.y == 20);
                for (auto* failure :
                     { &missingAnchor, &missingFloor, &dynamicFloor, &steep, &exitFloor, &submerged, &wall }) {
                    *failure = true;
                    if (failure == &missingAnchor)
                        play.sceneSegment = nullptr;
                    Vec3f rejected{};
                    assert(!Placement(&play, binding, 0, rejected));
                    assert(!PlaceWorldSeason(&play, binding, rejected));
                    play.sceneSegment = scene.get();
                    *failure = false;
                }
            }
        }
        ActorEntry rejected{};
        entrances->entrances[binding.entrance].room = binding.room + 1;
        assert(!NativeAnchor(&play, binding, rejected));
        entrances->entrances[binding.entrance].room = binding.room;
        entrances->entrances[binding.entrance].spawn = 1;
        assert(!NativeAnchor(&play, binding, rejected));
        entrances->entrances[binding.entrance].spawn = 0;
    }
    // Native alternates inherit lists already executed from the base header.
    const auto& binding = kBindings[0];
    entrances->entrances = { { 0, static_cast<u8>(binding.room) } };
    starts->startPositions[0].rot.y = 0;
    narrowFloor = true;
    Vec3f narrowPlacement{};
    assert(PlaceWorldSeason(&play, binding, narrowPlacement));
    assert(narrowPlacement.x == anchor.pos.x && narrowPlacement.z == anchor.pos.z + 55);
    narrowFloor = false;
    auto alternate = std::make_shared<SOH::Scene>();
    auto headers = std::make_shared<SOH::SetAlternateHeaders>(nullptr);
    headers->cmdId = SOH::SceneCommandID::SetAlternateHeaders;
    headers->headers = { alternate };
    scene->commands.push_back(headers);
    gSaveContext.sceneLayer = 1;
    ActorEntry inherited{};
    assert(NativeAnchor(&play, binding, inherited));
    assert(inherited.pos.x == starts->startPositions[0].pos.x);
    auto overrideStarts = std::make_shared<SOH::SetStartPositionList>(nullptr);
    overrideStarts->cmdId = SOH::SceneCommandID::SetStartPositionList;
    overrideStarts->startPositions = starts->startPositions;
    overrideStarts->startPositions[0].pos.x += 400;
    alternate->commands = { overrideStarts };
    assert(NativeAnchor(&play, binding, inherited));
    assert(inherited.pos.x == overrideStarts->startPositions[0].pos.x);
    headers->headers[0] = scene;
    assert(!NativeAnchor(&play, binding, inherited));
    headers->headers.clear(); // Break the deliberately malformed resource cycle.
    std::cout
        << "PASS MM fixed native-anchor transforms, unsafe geometry rejection and native idle/first-cycle guards\n";

    play.sceneId = SCENE_CLOCKTOWER;
    gSaveContext.sceneLayer = 0;
    play.roomCtx.curRoom.num = 0;
    play.roomCtx.status = 1;
    CollisionHeader collision{};
    play.colCtx.colHeader = &collision;
    play.gameplayFrames = 1;
    play.transitionTrigger = TRANS_TRIGGER_END;
    play.transitionMode = TRANS_MODE_INSTANCE_RUNNING;
    player.actor.bgCheckFlags = 0;
    assert(!Safe(&play, true));
    SpawnWorldSeasons();
    assert(summerAttempts == 0);

    play.roomCtx.status = 0;
    play.roomCtx.curRoom.segment = &play;
    play.transitionTrigger = TRANS_TRIGGER_START;
    SpawnWorldSeasons();
    assert(summerAttempts == 0);

    play.transitionTrigger = TRANS_TRIGGER_END;
    summerSpawnAllowed = false;
    SpawnWorldSeasons();
    assert(summerAttempts == 1); // The first ready frame is not a multiple of 16.
    play.gameplayFrames = 2;
    summerSpawnAllowed = true;
    SpawnWorldSeasons();
    assert(summerAttempts == 1); // A failed actor allocation is retried with pacing.
    play.gameplayFrames = 17;
    SpawnWorldSeasons();
    assert(summerAttempts == 2 && summerActor.actor.update == UpdateWorldSeason);
    auto* actor = &summerActor.actor;
    assert(kRewards[CUSTOM_ITEM_PARAM].payload == 1);
    ++play.gameplayFrames;
    SpawnWorldSeasons();
    assert(summerAttempts == 2); // The already-resident pickup is never duplicated.
    std::cout << "PASS MM summer pickup spawns on the first ready room frame, before fade and input gates clear\n";
}
