#include "global.h"
#include "mods/extended_inventory.h"
#include "2s2h/Enhancements/Graphics/MMFieldEffects.h"
#include "test_require.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <string.h>

SaveContext gSaveContext;
static RegEditor regs;
RegEditor* gRegEditor = &regs;
static PlayState play;
static Player player;
static Camera camera;
static CollisionHeader header;
static WaterBox boxes[40];
static Gfx commands[108];
static int season, grassEnabled, waterEnabled, density, distance, distant, reflections, lightweight;
static int savedWinter, savedSummer, iceEnabled, fallsEnabled, livingForest;
u8 Seasons_SeasonCount(void) {
    return savedWinter || savedSummer;
}
u8 Seasons_GetSeason(void) {
    return savedWinter ? SEASON_WINTER : savedSummer ? SEASON_SUMMER : SEASON_OFF;
}

int32_t CVarGetInteger(const char* name, int32_t fallback) {
    if (!strcmp(name, FIELD_SURFACE_ICE_CVAR))
        return iceEnabled;
    if (!strcmp(name, FIELD_SURFACE_FALL_CVAR))
        return fallsEnabled;
    if (!strcmp(name, MM_FIELD_GRASS_CVAR("LivingForest")))
        return livingForest;
    if (!strcmp(name, MM_FIELD_GRASS_CVAR("Enabled")))
        return grassEnabled;
    if (!strcmp(name, MM_FIELD_GRASS_CVAR("Density")))
        return density;
    if (!strcmp(name, MM_FIELD_GRASS_CVAR("Distance")))
        return distance;
    if (!strcmp(name, MM_FIELD_GRASS_CVAR("Distant")))
        return distant;
    if (!strcmp(name, MM_FIELD_WATER_CVAR("Enabled")))
        return waterEnabled;
    if (!strcmp(name, MM_FIELD_WATER_CVAR("Reflections")))
        return reflections;
    if (!strcmp(name, MM_FIELD_WATER_CVAR("Light")))
        return lightweight;
    return fallback;
}
int MMWeather_SeasonForPlay(const PlayState* p) {
    return season;
}
int MMWeather_IsWinterWater(const PlayState* p) {
    return season == SEASON_WINTER;
}

static int Field(Gfx g) {
    REQUIRE((g.words.w0 >> 24) == G_FIELD_GRASS);
    return (g.words.w0 >> 16) & 255;
}
static int Lo(Gfx g) {
    return g.words.w0 & 65535;
}

static void Init(void) {
    memset(&play, 0, sizeof(play));
    memset(&player, 0, sizeof(player));
    memset(&camera, 0, sizeof(camera));
    memset(&header, 0, sizeof(header));
    memset(&regs, 0, sizeof(regs));
    memset(boxes, 0, sizeof(boxes));
    grassEnabled = waterEnabled = reflections = 1;
    density = 2;
    distance = 14;
    distant = 1;
    lightweight = 0;
    season = -1;
    gSaveContext.gameMode = GAMEMODE_NORMAL;
    play.sceneId = SCENE_00KEIKOKU;
    play.roomCtx.curRoom.num = 0;
    play.skyboxId = SKYBOX_NORMAL_SKY;
    play.activeCamId = 0;
    play.cameraPtrs[0] = &camera;
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    play.colCtx.colHeader = &header;
    header.waterBoxes = boxes;
    play.envCtx.lightSettings.ambientColor[1] = 70;
    play.envCtx.lightSettings.light1Color[1] = 100;
    player.actor.world.pos = (Vec3f){ 100, 200, -300 };
    player.bodyPartsPos[PLAYER_BODYPART_LEFT_FOOT] = (Vec3f){ -1, 4, 8 };
    player.bodyPartsPos[PLAYER_BODYPART_RIGHT_FOOT] = (Vec3f){ 11, 14, -18 };
    camera.eye = (Vec3f){ -150, 25, 350 };
    R_UPDATE_RATE = 3;
    MMFieldEffects_Reset();
}

static void Step(int n) {
    while (n--) {
        ++play.gameplayFrames;
        MMFieldEffects_Update(&play);
    }
}

static void Grass(int expected) {
    Gfx* cursor = commands;
    int result = MMFieldGrass_Begin(&play, &cursor);
    REQUIRE(result == expected);
    if (result) {
        MMFieldGrass_End(&cursor);
        REQUIRE(cursor - commands == 9);
        REQUIRE(Field(commands[0]) == 20 && Lo(commands[0]) == 1 && commands[0].words.w1 == play.sceneId);
        REQUIRE(Field(commands[1]) == 0 && Field(commands[7]) == FIELD_GRASS_CONTEXT && Field(commands[8]) == 6);
    } else {
        REQUIRE(cursor == commands);
    }
}
static void GrottoActorNoop(Actor* actor, PlayState* current) {
    (void)actor;
    (void)current;
}

static void GrottoMouthChecks(void) {
    Init();
    // Open native and cross-game mouths, a visible scene exit, hidden types,
    // closed/dead/invalid/wrong-room actors and a non-mouth actor.
    Actor mouths[40] = { 0 };
    for (int i = 0; i < 40; ++i) {
        Actor* actor = &mouths[i];
        actor->id = ACTOR_DOOR_ANA;
        actor->update = actor->draw = GrottoActorNoop;
        actor->scale.x = .01f;
        actor->room = 0;
        actor->world.pos = (Vec3f){ -125, -15, 95 };
        actor->next = i + 1 < 40 ? &mouths[i + 1] : NULL;
    }
    mouths[1].params = 0x800;
    mouths[2].params = 0x300;
    mouths[3].params = 0x100;
    mouths[4].params = 0x200;
    mouths[5].scale.x = 0.f;
    mouths[6].update = NULL;
    mouths[7].world.pos.x = 32768.f;
    mouths[8].room = 3;
    mouths[9].id = ACTOR_EN_HOLL;
    mouths[10].draw = NULL;
    ActorListEntry* list = &play.actorCtx.actorLists[ACTORCAT_ITEMACTION];
    list->first = mouths;
    list->length = 11;
    Gfx* cursor = commands;
    REQUIRE(MMFieldGrass_Begin(&play, &cursor));
    REQUIRE(cursor - commands == 11);
    for (int i = 8; i < 11; ++i) {
        REQUIRE(Field(commands[i]) == 21 && (s16)Lo(commands[i]) == -125 && commands[i].words.w1 == 0xfff1005fu);
    }
    MMFieldGrass_End(&cursor);
    REQUIRE(Field(commands[11]) == 6);
    list->length = 40;
    // Reset previously filtered actors to exercise the hard packet limit.
    for (int i = 0; i < 40; ++i) {
        mouths[i].id = ACTOR_DOOR_ANA;
        mouths[i].params = 0;
        mouths[i].scale.x = .01f;
        mouths[i].room = 0;
        mouths[i].world.pos.x = -125.f;
        mouths[i].update = mouths[i].draw = GrottoActorNoop;
    }
    cursor = commands;
    REQUIRE(MMFieldGrass_Begin(&play, &cursor));
    REQUIRE(cursor - commands == 8 + 32);
}

static int Water(int room) {
    Gfx* cursor = commands;
    if (MMFieldWater_BeginRoom(&play, &cursor, room)) {
        REQUIRE(Field(commands[0]) == 7);
        MMFieldWater_End(&cursor);
        REQUIRE(Field(cursor[-1]) == 8);
    }
    return cursor - commands;
}
static void Box(int i, int room, int flag19, s16 x, s16 y, s16 z, s16 width, s16 length) {
    boxes[i].minPos = (Vec3s){ x, y, z };
    boxes[i].properties = WATERBOX_PROPERTIES(124, 21, room, flag19);
    boxes[i].xLength = width;
    boxes[i].zLength = length;
}

int main(void) {
    Init();
    Step(1);
    Grass(1);
    REQUIRE(commands[1].words.w1 == 1 && (Lo(commands[1]) & 127) == (2 | (14 << 2)));
    REQUIRE(Field(commands[2]) == 1 && (s16)Lo(commands[2]) == -150 && commands[2].words.w1 == 0x0019015eu);
    REQUIRE(Field(commands[3]) == 2 && Lo(commands[3]) == 100 && commands[3].words.w1 == 0x00c8fed4u);
    REQUIRE(Field(commands[4]) == 3 && (s16)Lo(commands[4]) == -1 && commands[4].words.w1 == 0x00040008u);
    REQUIRE(Field(commands[5]) == 4 && Lo(commands[5]) == 11 && commands[5].words.w1 == 0x000effeeu);
    REQUIRE(Field(commands[6]) == 5 && Lo(commands[6]) == 170 && commands[6].words.w1 == 1);
    const int variants[] = { 3, 0, 1, 2 };
    for (season = SEASON_SPRING; season <= SEASON_WINTER; ++season) {
        Grass(1);
        REQUIRE(((Lo(commands[1]) >> 7) & 3) == variants[season]);
    }
    season = -1;
    MMFieldEffects_Update(&play);
    Grass(1);
    REQUIRE(commands[1].words.w1 == 1); // no additional updates/draws
    R_UPDATE_RATE = 1;
    Step(3);
    Grass(1);
    REQUIRE(commands[1].words.w1 == 2);
    play.pauseCtx.state = PAUSE_STATE_MAIN;
    Step(10);
    Grass(1);
    REQUIRE(commands[1].words.w1 == 2 && (Lo(commands[1]) & (1 << 9)));
    play.pauseCtx.state = PAUSE_STATE_OFF;
    density = 99;
    distance = -1;
    distant = 99;
    Grass(1);
    REQUIRE((Lo(commands[1]) & 127) == (2 | (14 << 2)) && commands[6].words.w1 == 1);
    play.sceneId = SCENE_26SARUNOMORI;
    Grass(1);
    REQUIRE(Lo(commands[6]) == 170);
    livingForest = 1;
    Grass(1);
    REQUIRE(Lo(commands[6]) == (170 | FIELD_GRASS_LIVING_FOREST));
    play.sceneId = SCENE_24KEMONOMITI;
    Grass(1);
    REQUIRE(Lo(commands[6]) == (170 | FIELD_GRASS_LIVING_FOREST));
    play.sceneId = SCENE_ALLEY;
    Grass(1);
    REQUIRE(Lo(commands[6]) == 170);
    livingForest = 0;
    Step(1);
    Grass(1);
    REQUIRE(commands[6].words.w1 == 0 && commands[1].words.w1 == 0);
    play.sceneId = SCENE_30GYOSON;
    play.roomCtx.prevRoom.num = -1;
    play.roomCtx.curRoom.num = 2;
    gSaveContext.save.day = 3;
    gSaveContext.save.isNight = 1;
    Grass(1);
    REQUIRE(Lo(commands[7]) == 0xff02 && (commands[7].words.w1 & 0x1ff00) == 0x10300);
    u32 original = commands[7].words.w1;
    WEEKEVENTREG(WEEKEVENTREG_CLEARED_GREAT_BAY_TEMPLE >> 8) ^= WEEKEVENTREG_CLEARED_GREAT_BAY_TEMPLE & 0xff;
    Grass(1);
    REQUIRE((original ^ commands[7].words.w1) == (1u << 21));
    WEEKEVENTREG(WEEKEVENTREG_CLEARED_GREAT_BAY_TEMPLE >> 8) ^= WEEKEVENTREG_CLEARED_GREAT_BAY_TEMPLE & 0xff;
    play.roomCtx.prevRoom.num = play.roomCtx.curRoom.num = 0;
    gSaveContext.save.day = gSaveContext.save.isNight = 0;
    play.sceneId = SCENE_INSIDETOWER;
    Grass(0);
    play.sceneId = SCENE_00KEIKOKU;
    grassEnabled = 0;
    Grass(0);
    grassEnabled = 1;
    camera.stateFlags = CAM_STATE_UNDERWATER;
    Grass(0);

    GrottoMouthChecks();

    Init();
    Step(4);
    REQUIRE(Water(0) == 0);
    header.numWaterBoxes = 6;
    Box(0, 0, 0, -500, -17, 300, 1200, 600);
    Box(1, 1, 0, -100, 45, -50, 200, 100);
    Box(2, WATERBOX_ROOM_ALL, 0, 10, 15, 20, 40, 60);
    Box(3, 0, 1, 12, 14, 16, 18, 20);
    Box(4, 0, 0, 0, -32000, 0, 30, 30);
    Box(5, 0, 0, 0, 0, 0, 0, 30);
    REQUIRE(Water(0) == 8 && Lo(commands[0]) == (170 | 512) && commands[0].words.w1 == 4);
    REQUIRE(Field(commands[1]) == 10 && (s32)commands[1].words.w1 == -17);
    REQUIRE(Field(commands[2]) == 11 && Lo(commands[2]) == 1200 && (s32)commands[2].words.w1 == -500);
    REQUIRE(Field(commands[3]) == 12 && Lo(commands[3]) == 600 && commands[3].words.w1 == 300);
    REQUIRE(Field(commands[4]) == 10 && commands[4].words.w1 == 15);
    REQUIRE(Water(1) == 8 && commands[1].words.w1 == 45);
    REQUIRE(Water(2) == 5 && commands[1].words.w1 == 15);
    REQUIRE(Water(-1) == 0 && Water(WATERBOX_ROOM_ALL) == 0);
    reflections = 0;
    lightweight = 1;
    IREG(72) = 1;
    REQUIRE(Water(0) == 8 && Lo(commands[0]) == (170 | 1024 | 2048));
    Gfx* cursor = commands;
    REQUIRE(MMFieldWater_BeginActor(&play, &cursor));
    MMFieldWater_End(&cursor);
    REQUIRE(cursor - commands == 2 && Field(commands[0]) == 7 && Field(commands[1]) == 8);
    REQUIRE(Lo(commands[0]) == (170 | 1024 | 2048 | 4096));
    season = SEASON_WINTER;
    REQUIRE(Water(0) == 0);
    iceEnabled = 1;
    REQUIRE(Water(0) == 0); // preview only
    savedWinter = 1;
    REQUIRE(Water(0) == 8 && (Lo(commands[0]) & FIELD_SURFACE_ICE));
    waterEnabled = 0;
    REQUIRE(Water(0) == 8);
    cursor = commands;
    REQUIRE(MMFieldSurface_BeginActor(&play, &cursor, FIELD_SURFACE_ICE));
    MMFieldWater_End(&cursor);
    REQUIRE(cursor - commands == 2 &&
            (Lo(commands[0]) & (FIELD_SURFACE_ACTOR | FIELD_SURFACE_ICE | FIELD_SURFACE_ONLY)) ==
                (FIELD_SURFACE_ACTOR | FIELD_SURFACE_ICE | FIELD_SURFACE_ONLY));
    cursor = commands;
    REQUIRE(!MMFieldSurface_BeginActor(&play, &cursor, FIELD_SURFACE_FALL));
    fallsEnabled = 1;
    REQUIRE(MMFieldSurface_BeginActor(&play, &cursor, FIELD_SURFACE_FALL));
    MMFieldWater_End(&cursor);
    REQUIRE(cursor - commands == 2 && (Lo(commands[0]) & FIELD_SURFACE_FALL));
    iceEnabled = savedWinter = fallsEnabled = 0;
    waterEnabled = 1;
    season = -1;
    play.sceneId = SCENE_20SICHITAI;
    REQUIRE(Water(0) > 0 && Water(1) > 0);
    header.numWaterBoxes = 3;
    Box(0, 0, 0, -1200, 0, -800, 5200, 6000);
    Box(1, 1, 0, -2000, 0, 800, 3200, 4000);
    Box(2, 2, 0, 3000, 0, -1800, 1400, 1400);
    boxes[0].properties = WATERBOX_PROPERTIES(0, 1, 0, 0);
    boxes[1].properties = WATERBOX_PROPERTIES(0, 4, 1, 0);
    boxes[2].properties = WATERBOX_PROPERTIES(0, 1, 2, 0);
    REQUIRE(Water(0) == 6 && Field(commands[1]) == FIELD_SURFACE_POLICY && Lo(commands[1]) == FIELD_ROOM_SWAMP &&
            Lo(commands[2]) == 0);
    REQUIRE(Water(2) == 6 && Lo(commands[2]) == 0);
    REQUIRE(Water(1) == 6 && Field(commands[2]) == 10 && Lo(commands[2]) == FIELD_WATER_POISON);
    REQUIRE(commands[2].words.w1 == 0 && (s32)commands[3].words.w1 == -2000 && Lo(commands[4]) == 4000);
    cursor = commands;
    REQUIRE(!MMFieldWater_BeginActor(&play, &cursor) && cursor == commands);
    boxes[1].properties |= WATERBOX_FLAG_19;
    REQUIRE(Water(1) == 0);
    boxes[1].properties &= ~WATERBOX_FLAG_19;
    waterEnabled = 0;
    REQUIRE(Water(1) == 0);
    waterEnabled = iceEnabled = savedWinter = 1;
    season = SEASON_WINTER;
    REQUIRE(Water(1) == 6 && !(Lo(commands[0]) & FIELD_SURFACE_ICE));
    season = -1;
    iceEnabled = savedWinter = 0;
    play.sceneId = SCENE_20SICHITAI2;
    REQUIRE(Water(1) == 6 && Lo(commands[2]) == 0);
    boxes[1].properties = WATERBOX_PROPERTIES(0, 1, 1, 0);
    REQUIRE(Water(1) == 6 && Lo(commands[2]) == 0);
    play.sceneId = SCENE_20SICHITAI;
    REQUIRE(Water(1) == 6 && Lo(commands[2]) == 0);
    // Saved Summer works regardless of water graphics or preview. Boat access
    // remains enabled; its path is independent of the static water box.
    waterEnabled = 0;
    savedSummer = 1;
    REQUIRE(MMFieldWater_IsSummerDry(&play) && Water(0) == 6 && Lo(commands[1]) == (FIELD_ROOM_SWAMP | FIELD_ROOM_DRY));
    REQUIRE(Water(1) == 6 && Water(2) == 6);
    // Exercise real native water queries, not merely the renderer packet.
    for (int room = 0; room < 3; ++room) {
        WaterBox* result = NULL;
        f32 surface = 99.0f;
        s32 bgId = -1;
        Vec3f pos = { boxes[room].minPos.x + 50, 0, boxes[room].minPos.z + 50 };
        play.roomCtx.curRoom.num = room;
        REQUIRE(!WaterBox_GetSurface1(&play, &play.colCtx, pos.x, pos.z, &surface, &result));
        REQUIRE(WaterBox_GetSurface2(&play, &play.colCtx, &pos, 5, &result, &bgId) == -1);
        savedSummer = 0;
        REQUIRE(WaterBox_GetSurface1(&play, &play.colCtx, pos.x, pos.z, &surface, &result));
        REQUIRE(result == &boxes[room] && surface == 0.0f);
        REQUIRE(WaterBox_GetSurface2(&play, &play.colCtx, &pos, 5, &result, &bgId) == room);
        savedSummer = 1;
    }
    play.roomCtx.curRoom.num = 0;
    play.sceneId = SCENE_20SICHITAI2;
    REQUIRE(MMFieldWater_IsSummerDry(&play) && Water(0) == 6);
    play.mainCamera.setting = CAM_SET_BOAT_CRUISE;
    REQUIRE(MMFieldWater_IsSummerDry(&play));
    play.mainCamera.setting = 0;
    play.sceneId = SCENE_24KEMONOMITI;
    REQUIRE(MMFieldWater_IsSummerDry(&play) && Water(0) == 6);
    play.sceneId = SCENE_ROMANYMAE;
    REQUIRE(!MMFieldWater_IsSummerDry(&play) && Water(0) == 0);
    play.sceneId = SCENE_26SARUNOMORI;
    REQUIRE(!MMFieldWater_IsSummerDry(&play));
    play.sceneId = SCENE_21MITURINMAE;
    REQUIRE(MMFieldWater_IsSummerDry(&play) && Water(0) == 0);
    gSaveContext.sceneLayer = 1;
    REQUIRE(!MMFieldWater_IsSummerDry(&play));
    gSaveContext.sceneLayer = 0;
    savedSummer = 0;
    waterEnabled = 1;
    cursor = commands;
    REQUIRE(MMFieldWater_BeginWoodfall(&play, &cursor, true, true));
    MMFieldWater_End(&cursor);
    REQUIRE(cursor - commands == 3 && Field(commands[1]) == FIELD_WATER_ACTOR_STYLE &&
            Lo(commands[1]) == (FIELD_WATER_POISON | FIELD_WATER_NATIVE_DEPTH));
    cursor = commands;
    REQUIRE(MMFieldWater_BeginWoodfall(&play, &cursor, false, false));
    MMFieldWater_End(&cursor);
    REQUIRE(cursor - commands == 3 && Lo(commands[1]) == 0);
    waterEnabled = 0;
    cursor = commands;
    REQUIRE(!MMFieldWater_BeginWoodfall(&play, &cursor, true, true));
    play.sceneId = SCENE_00KEIKOKU;
    waterEnabled = 0;
    REQUIRE(Water(0) == 0);
    waterEnabled = 1;
    header.numWaterBoxes = 40;
    for (int i = 0; i < 40; ++i)
        Box(i, 0, 0, 0, 0, 0, 10, 10);
    REQUIRE(Water(0) == 98); // maximum 32 boxes, plus begin/end
    puts("PASS MM dynamic field host: full identity, seasonal feet, timing, room flags, signed bounds, actor and "
         "fallback scopes, visible grotto-mouth exclusions");
    return 0;
}
