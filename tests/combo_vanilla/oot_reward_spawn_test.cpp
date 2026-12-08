// Production placement/spawn scheduling; native layouts, controlled world services.
#include "combo/vanilla/ComboVanillaRewards.h"
extern "C" {
#include "global.h"
#include "mods/extended_inventory.h"
#include "mods/nei_save.h"
#include "soh/Enhancements/randomizer/randomizer_entrance.h"
#include "soh/Enhancements/randomizer/randomizer_grotto.h"
SaveContext gSaveContext{};
PlayState* gPlayState = nullptr;
EntranceInfo* gEntranceTable = nullptr;
}
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
using namespace ComboVanilla;

static PlayState play;
static Player player;
static ActorEntry entrance;
static Actor spawned;
static CollisionPoly floorPoly;
static CollisionPoly wallPoly;
static Vec3i wallVertices[3];
static bool nativeWall;
static int degenerateRays;
static bool active, blockingCs, prerequisite, collected, noFloor, wet, wall, exitFloor, centerBlocked;
static int spawns, queries, monitors;
static NeiSaveData nei;
static int seasonGrants;
static u8 startingAge = RO_AGE_CHILD, shuffledSpawn = 0;
static s16 expectedSpawnSource, spawnOverride, resolvedSpawn;
static s8 activeGrotto = -1;
static s16 sActorId = 0x700;
static Vec3f sEntryPosition{};
static bool sEntryReady = false;
static int sLastSpawnRoom = -1;
static const Reward* sReceiptReward = nullptr;
static const Reward& training = *FindReward("vanilla.nei.cane.stone");
static const Reward* availableReward = &training;
static bool Active() { return active; }
static bool NativePrerequisite(std::string_view) { return prerequisite; }
static bool NativeOwned(const Reward&) { return false; }
static bool AcknowledgeOwned(const Reward&) { std::abort(); }
static void MonitorReceipt() { ++monitors; }
static int Host(RewardAction action, const Reward& reward, int) {
    if (action != RewardAction::Query) std::abort();
    ++queries;
    return &reward != availableReward || collected ? 1 : 0;
}
struct SaveManager { static SaveManager* Instance; } saveManager;
SaveManager* SaveManager::Instance = &saveManager;
struct ActorDB { static ActorDB* Instance; } actorDatabase;
ActorDB* ActorDB::Instance = &actorDatabase;
static void Live(Actor*, PlayState*) {}
s32 CollisionPoly_LineVsPoly(CollisionPoly*, Vec3i*, Vec3f*, Vec3f*, Vec3f*, s32, f32);
extern "C" {
void lusprintf(const char*, int, int, const char*, ...) {}
NeiSaveData* Nei_Save() { return &nei; }
u8 Seasons_HasRod() { return nei.seasonsRodOwned; }
u8 Seasons_GetSeason() { return nei.season; }
void Seasons_SetSeason(u8 season) { nei.season = season; }
void Seasons_GrantSeason(u8 season) {
    ++seasonGrants;
    nei.seasonsOwned |= 1u << season;
    nei.seasonsRodOwned = 1;
    nei.season = season;
}
u8 Randomizer_GetSettingValue(RandomizerSettingKey key) {
    if (key == RSK_SELECTED_STARTING_AGE) return startingAge;
    if (key == RSK_SHUFFLE_OVERWORLD_SPAWNS) return shuffledSpawn;
    std::abort();
}
s16 Entrance_GetOverride(s16 source) {
    if (source != expectedSpawnSource) std::abort();
    return spawnOverride;
}
s16 Entrance_PeekNextIndexOverride(s16 source) {
    if (source != expectedSpawnSource) std::abort();
    return resolvedSpawn;
}
s8 Grotto_CurrentGrotto() { return activeGrotto; }
s32 Player_InCsMode(PlayState*) { return blockingCs; }
f32 BgCheck_EntityRaycastFloor5(PlayState*, CollisionContext*, CollisionPoly** poly, s32* bg,
                              Actor*, Vec3f* probe) {
    *bg = BGCHECK_SCENE;
    if (noFloor || (centerBlocked && probe->x == 0 && probe->z == 0)) {
        *poly = nullptr;
        return BGCHECK_Y_MIN;
    }
    *poly = &floorPoly;
    return 0;
}
u32 SurfaceType_GetSceneExitIndex(CollisionContext*, CollisionPoly*, s32) { return exitFloor; }
s32 WaterBox_GetSurface1(PlayState*, CollisionContext*, f32, f32, f32* height, WaterBox**) {
    *height = 10;
    return wet;
}
s32 BgCheck_EntityLineTest1(CollisionContext*, Vec3f* from, Vec3f* to, Vec3f* hit, CollisionPoly**,
                          s32, s32, s32, s32 oneFace, s32*) {
    const bool zero = from->x == to->x && from->y == to->y && from->z == to->z;
    degenerateRays += zero;
    if (nativeWall)
        return CollisionPoly_LineVsPoly(&wallPoly, wallVertices, from, to, hit, oneFace, 1.0f);
    return wall && !zero;
}
Actor* Actor_Spawn(ActorContext* actors, PlayState*, s16 id, f32 x, f32 y, f32 z,
                   s16, s16, s16, s16 params) {
    ++spawns;
    spawned = {};
    spawned.id = id;
    spawned.params = params;
    spawned.update = Live;
    spawned.world.pos = {x, y, z};
    spawned.next = actors->actorLists[ACTORCAT_NPC].head;
    actors->actorLists[ACTORCAT_NPC].head = &spawned;
    return &spawned;
}
}
/* PRODUCTION */

static void Check(bool value, const char* why) {
    if (!value) { std::fprintf(stderr, "FAIL: %s\n", why); std::exit(1); }
}
static void Reset(unsigned frame = 1) {
    play = {}; player = {}; entrance = {}; spawned = {}; gSaveContext = {}; floorPoly = {};
    active = prerequisite = true;
    blockingCs = collected = noFloor = wet = wall = exitFloor = centerBlocked = false;
    spawns = queries = monitors = 0;
    nei = {};
    seasonGrants = 0;
    availableReward = &training;
    startingAge = RO_AGE_CHILD;
    shuffledSpawn = 0;
    nativeWall = false; degenerateRays = 0;
    sReceiptReward = nullptr;
    sEntryReady = false; sLastSpawnRoom = -1; sEntryPosition = {};
    SaveManager::Instance = &saveManager; ActorDB::Instance = &actorDatabase;
    gPlayState = &play;
    play.sceneNum = SCENE_GERUDO_TRAINING_GROUND; play.roomCtx.curRoom.num = 0;
    play.gameplayFrames = frame; play.state.running = true;
    play.linkActorEntry = &entrance;
    entrance.pos = {0, 0, 300};
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head = &player.actor;
    player.actor.floorPoly = &floorPoly; player.actor.floorBgId = BGCHECK_SCENE;
    floorPoly.normal.y = 32767;
    gSaveContext.entranceIndex = ENTR_GERUDO_TRAINING_GROUND_ENTRANCE;
}
static void Center() {
    Reset(16);
    Vec3f point{};
    Check(SafeRewardPosition(&play, {}, 0, point, true) && point.x == 0 && point.z == 0 && point.y == 22,
          "a supported center can serve as the last available landing");
    centerBlocked = true;
    Check(SafeRewardPosition(&play, {}, 0, point, true) && std::abs(point.x) <= 95 && std::abs(point.z) <= 95 &&
          (point.x != 0 || point.z != 0),
          "unsafe center must use a validated nearby fallback");
    Reset(16);
    availableReward = FindReward("vanilla.nei.rod_of_seasons");
    play.sceneNum = SCENE_LOST_WOODS;
    gSaveContext.entranceIndex = ENTR_LOST_WOODS_SOUTH_EXIT;
    SpawnRewards();
    Check(spawns == 0, "legacy standalone Rod actor does not duplicate the four world pickups");
    std::puts("PASS safe starting landing fallback and retirement of the old standalone Rod pickup");
}
static void Timing() {
    for (unsigned phase = 0; phase < 16; ++phase) {
        Reset(phase); SpawnRewards();
        Check(spawns == 1, "first eligible spawn must not wait for a modulo-sixteen frame");
        for (unsigned frame = phase + 1; frame < phase + 33; ++frame) {
            play.gameplayFrames = frame; SpawnRewards();
        }
        Check(spawns == 1, "repeated scans must not duplicate the actor");
    }
    Reset(1); player.actor.floorPoly = nullptr; SpawnRewards();
    Check(spawns == 0 && !sEntryReady, "entry capture must wait for collision readiness");
    player.actor.floorPoly = &floorPoly; play.gameplayFrames = 2; SpawnRewards();
    Check(spawns == 1, "newly ready floor must trigger the first attempt immediately");
    Reset(1); play.roomCtx.curRoom.num = 1; SpawnRewards();
    Check(spawns == 0, "non-source room arrival must not spawn the reward");
    play.roomCtx.curRoom.num = 0; play.gameplayFrames = 2; SpawnRewards();
    Check(spawns == 1, "room-zero arrival must not wait for the periodic scan");
    std::puts("PASS all16 frame phases, late floor readiness, room arrival and duplicate suppression");
}
static void Safety() {
    for (int condition = 0; condition < 16; ++condition) {
        Reset(1);
        switch (condition) {
            case 0: active = false; break;
            case 1: play.transitionTrigger = TRANS_TRIGGER_START; break;
            case 2: play.transitionMode = TRANS_MODE_INSTANCE_RUNNING; break;
            case 3: play.pauseCtx.state = 1; break;
            case 4: play.csCtx.state = CS_STATE_SKIPPABLE_EXEC; break;
            case 5: blockingCs = true; break;
            case 6: player.stateFlags1 = PLAYER_STATE1_TALKING; break;
            case 7: sReceiptReward = &training; break;
            case 8: SaveManager::Instance = nullptr; break;
            case 9: ActorDB::Instance = nullptr; break;
            case 10: collected = true; break;
            case 11: prerequisite = false; break;
            case 12: noFloor = true; break;
            case 13: wet = true; break;
            case 14: wall = true; break;
            case 15: exitFloor = true; break;
        }
        SpawnRewards();
        Check(spawns == 0, "unsafe, collected or ineligible reward must remain unspawned");
        Check(monitors == 1, "receipt monitoring must run even when spawning is blocked");
    }
    Reset(16); sEntryReady = true; sEntryPosition = {120, 0, 400};
    const auto& another = *FindReward("vanilla.nei.deku_leaf");
    play.sceneNum = SCENE_SACRED_FOREST_MEADOW;
    gSaveContext.entranceIndex = ENTR_SACRED_FOREST_MEADOW_SOUTH_EXIT;
    Vec3f point{};
    Check(Anchor(another, NativeBinding(another.location), point) && point.x == 120 && point.z == 400,
          "other reward anchors must retain native entry-relative placement");
    std::puts("PASS native transition/interaction/receipt gates and loaded floor/water/wall/exit controls");
}
static void WallClearance() {
    for (int direction = 0; direction < 4; ++direction) {
        const int axis = direction / 2;
        const s16 normal = direction % 2 ? -32767 : 32767;
        Reset(1); nativeWall = true; wallPoly = {};
        wallPoly.flags_vIA = 0; wallPoly.flags_vIB = 1; wallPoly.vIC = 2;
        if (axis == 0) {
            wallPoly.normal.x = normal;
            wallVertices[0] = {0, -100, -20}; wallVertices[1] = {0, 100, -20}; wallVertices[2] = {0, 0, 20};
        } else {
            wallPoly.normal.z = normal;
            wallVertices[0] = {-20, -100, 0}; wallVertices[1] = {-20, 100, 0}; wallVertices[2] = {20, 0, 0};
        }
        Vec3f point{};
        Check(SafeRewardPosition(&play, {}, 0, point, true) && (point.x != 0 || point.z != 0),
              "actual native wall intersection at center must select a clear nearby fallback");
        Check(degenerateRays == 0, "preferred center must use meaningful nonzero wall probes");
    }
    std::puts("PASS actual native wall triangles at center in both axes and nonzero clearance rays");
}
static void FixedSeason() {
    Reset(16);
    static EntranceInfo entranceTable[ENTR_MAX]{};
    EntranceEntry entrances[2]{};
    ActorEntry starts[2]{};
    const auto binding = NativeBinding("zoras_river");
    gEntranceTable = entranceTable;
    entranceTable[binding.entrance].scene = binding.scene;
    entranceTable[binding.entrance].spawn = 1;
    entrances[1].spawn = 1;
    entrances[1].room = 0;
    starts[1].pos = { 270, 0, -155 };
    play.sceneNum = binding.scene;
    play.setupEntranceList = entrances;
    Vec3f anchor{};
    ComboFixedSeasonOot_BeginScene(&play);
    Check(!FixedSeasonAnchor(&play, binding, anchor), "season waits for the active native scene lists");
    ComboFixedSeasonOot_ReadEntrances(&play, 2);
    ComboFixedSeasonOot_ReadSpawns(&play, starts, 2);
    Check(FixedSeasonAnchor(&play, binding, anchor) && anchor.x == 270 && anchor.z == -155,
          "season reads the fixed native entrance, independently of current arrival");
    play.roomCtx.curRoom.num = 1;
    Check(!FixedSeasonAnchor(&play, binding, anchor), "season only belongs in its source room");
    play.roomCtx.curRoom.num = 0;
    ComboFixedSeasonOot_ReadSpawns(&play, starts, 1);
    Check(!FixedSeasonAnchor(&play, binding, anchor), "season rejects out-of-range alternate-header starts");
    ComboFixedSeasonOot_BeginScene(&play);
    Check(!FixedSeasonAnchor(&play, binding, anchor), "reused PlayState rejects old scene header pointers");
    entranceTable[ENTR_LINKS_HOUSE_CHILD_SPAWN] = { SCENE_LINKS_HOUSE, 0, 0 };
    entranceTable[ENTR_TEMPLE_OF_TIME_WARP_PAD] = { SCENE_TEMPLE_OF_TIME, 7, 0 };
    gSaveContext.linkAge = LINK_AGE_CHILD;
    Check(FixedSeasonStartBinding().entrance == ENTR_LINKS_HOUSE_CHILD_SPAWN, "vanilla Summer starts at Link's House");
    gSaveContext.linkAge = LINK_AGE_ADULT;
    Check(FixedSeasonStartBinding().entrance == ENTR_TEMPLE_OF_TIME_WARP_PAD, "adult vanilla Summer uses the Temple");
    gSaveContext.ship.quest.id = QUEST_RANDOMIZER;
    Check(FixedSeasonStartBinding().entrance == ENTR_LINKS_HOUSE_CHILD_SPAWN, "child Summer starts at Link's House");
    startingAge = RO_AGE_ADULT;
    Check(FixedSeasonStartBinding().entrance == ENTR_TEMPLE_OF_TIME_WARP_PAD, "adult Summer starts at the Temple of Time");
    shuffledSpawn = 1;
    expectedSpawnSource = ENTR_HYRULE_FIELD_10;
    spawnOverride = resolvedSpawn = binding.entrance;
    Check(FixedSeasonStartBinding().scene == SCENE_ZORAS_RIVER, "adult Summer follows the seeded spawn override");
    startingAge = RO_AGE_CHILD;
    expectedSpawnSource = ENTR_LINKS_HOUSE_CHILD_SPAWN;
    spawnOverride = ENTRANCE_GROTTO_LOAD_START + 2;
    activeGrotto = 1;
    Check(FixedSeasonStartBinding().entrance == -1, "a different grotto with the same scene has no Summer");
    activeGrotto = 2;
    Check(FixedSeasonStartBinding().entrance == resolvedSpawn, "Summer follows a materialized grotto start");
    ComboFixedSeasonOot_ReadEntrances(&play, 2);
    ComboFixedSeasonOot_ReadSpawns(&play, starts, 2);
    play.curSpawn = 1;
    entrance.pos = { 132, 0, 86 };
    Check(FixedSeasonAnchor(&play, binding, anchor, true) && anchor.x == 132 && anchor.z == 86,
          "Summer uses the actual loaded landing after a native spawn adjustment");
    Vec3f pickup{};
    Check(SafeRewardPosition(&play, anchor, 0, pickup), "the seeded start supports an item-free nearby pickup");
    gEntranceTable = nullptr;
    std::puts("PASS fixed seasons: loaded header lifetime, child and adult starts, shuffled grotto identity and safe landing");
}
static void WorldGrant() {
    for (const int quest : { QUEST_NORMAL, QUEST_RANDOMIZER }) {
        Reset();
        active = false;
        gSaveContext.ship.quest.id = static_cast<decltype(gSaveContext.ship.quest.id)>(quest);
        GetItemEntry entry{};
        entry.getItemId = RG_SEASON_SUMMER;
        Check(!WorldSeasonGrant(&play, entry), "ordinary shuffled receipt follows normal rando handling");
        entry.textId = kWorldSeasonText + 1;
        Check(WorldSeasonGrant(&play, entry) && seasonGrants == 0, "stale world receipt cannot grant or hit the ledger");
        player.stateFlags1 |= PLAYER_STATE1_GETTING_ITEM;
        player.getItemEntry = entry;
        Check(WorldSeasonGrant(&play, entry) && nei.seasonsOwned == (1u << 1) && nei.seasonsRodOwned,
              "the first retrieved world season grants exactly its bit and the Rod");
        Check(nei.season == SEASON_OFF, "the first world pickup leaves the new Rod off");
        Check(WorldSeasonGrant(&play, entry) && seasonGrants == 1, "the world grant is idempotent");
        Seasons_SetSeason(SEASON_SUMMER);
        entry.getItemId = RG_SEASON_WINTER;
        entry.textId = kWorldSeasonText + SEASON_WINTER;
        player.getItemEntry = entry;
        Check(WorldSeasonGrant(&play, entry) && nei.seasonsOwned == ((1u << SEASON_SUMMER) | (1u << SEASON_WINTER)) &&
              nei.season == SEASON_SUMMER, "collecting another season preserves the player's selection");
    }
    std::puts("PASS world pickups grant only the season and Rod in both ordinary and rando files");
}
int main(int argc, char** argv) {
    const std::string_view selected = argc > 1 ? argv[1] : "all";
    if (selected == "all" || selected == "center") Center();
    if (selected == "all" || selected == "timing") Timing();
    if (selected == "all" || selected == "safety") Safety();
    if (selected == "all" || selected == "fixed-season") {
        FixedSeason();
        WorldGrant();
    }
    if (selected == "all" || selected == "wall") WallClearance();
}
