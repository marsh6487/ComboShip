#include "global.h"
#include "mods/season_water_scroll.h"
#include "soh/unbound/SceneDB.h"
#include "soh/Enhancements/audio/SeasonWeather.h"
#include "../../combo/render/FieldFogHost.h"
#include "../../combo/render/FieldEnvironmentHost.h"
#include <assert.h>
#include <math.h>
#include <string.h>
#include <stdio.h>

SaveContext gSaveContext;
uintptr_t gSegments[NUM_SEGMENTS];
static GameInfo gameInfo;
GameInfo* gGameInfo = &gameInfo;
static PlayState play;
static Player player;
static Camera camera;
static FieldFogHostState sFieldFog;
static CollisionHeader header;
static WaterBox boxes[3];
static LightInfo light;
static LightNode node;
static Gfx commands[160];
static int fogOption = 1, fogDensity = 100, season = 1, frozen, dry, environment, strength = 100;

static unsigned actorLights;
static int height = 65, strike, stormOption = 1;
int32_t CVarGetInteger(const char* name, int32_t fallback) {
    if (!strcmp(name, FIELD_ENV_CVAR("FogHeight")))
        return height;
    if (!strcmp(name, FIELD_ENV_CVAR("Storm")))
        return stormOption;
    if (!strcmp(name, FIELD_ENV_CVAR("Enabled")))
        return environment;
    if (!strcmp(name, FIELD_ENV_CVAR("Strength")))
        return strength;
    if (!strcmp(name, FIELD_ENV_CVAR("FireArrows")))
        return (actorLights & FIELD_EMITTER_FIRE) != 0;
    if (!strcmp(name, FIELD_ENV_CVAR("Magic")))
        return (actorLights & FIELD_EMITTER_MAGIC) != 0;
    if (!strcmp(name, FIELD_ENV_CVAR("Fairies")))
        return (actorLights & FIELD_EMITTER_FAIRY) != 0;
    if (!strcmp(name, FIELD_ENV_CVAR("Forms")))
        return (actorLights & FIELD_EMITTER_FORM) != 0;
    if (!strcmp(name, CVAR_ENHANCEMENT("DynamicFog")))
        return fogOption;
    if (!strcmp(name, CVAR_ENHANCEMENT("DynamicFogDensity")))
        return fogDensity;
    return fallback;
}

int32_t SeasonWeather_SeasonForPlay(const PlayState* current) {
    return season;
}

s32 SeasonScene_IsWaterScrollFrozen(const PlayState* current) {
    return frozen;
}

s32 SeasonScene_DriesRoomPools(const PlayState* current) {
    return dry;
}

#include "fast/FieldSurfaceMaterial.h"
static u16 OotStormLight(const PlayState* play) {
    (void)play;
    return strike;
}
#include "mods/market_weather.h"
#include "dynamic_fog_native.inc"

static unsigned Field(Gfx cmd) {
    assert((cmd.words.w0 >> 24) == G_FIELD_GRASS);
    return (cmd.words.w0 >> 16) & 255;
}

static unsigned Lo(Gfx cmd) {
    return cmd.words.w0 & 65535;
}

static void Step(void) {
    ++play.gameplayFrames;
    DynamicFog_Update(&play);
}

static int Draw(void) {
    Gfx* cursor = commands;
    if (!DynamicFog_Begin(&play, &cursor)) {
        assert(cursor == commands);
        return 0;
    }
    assert(Field(commands[0]) == 26 && Field(commands[1]) == 27 && Field(commands[2]) == 28);
    assert((Lo(commands[2]) & 7u) == (play.sceneNum == SCENE_ICE_CAVERN ? 6u
                                      : season == 3                     ? 2u
                                                                        : 0u) &&
           commands[2].words.w1 == (((u32)(u16)play.sceneNum << 16) | (u16)play.roomCtx.curRoom.num));
    return cursor - commands;
}

int main(void) {
    gSaveContext.gameMode = GAMEMODE_NORMAL;
    gSaveContext.dayTime = 0;
    play.sceneNum = SCENE_LAKE_HYLIA;
    play.roomCtx.curRoom.num = 0;
    play.roomCtx.prevRoom.num = -1;
    play.cameraPtrs[0] = &camera;
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head = &player.actor;
    player.actor.world.pos = (Vec3f){ -10.f, -20.f, 30.f };
    play.envCtx.unk_EE[1] = 30;
    light.type = LIGHT_POINT_GLOW;
    light.params.point = (LightPoint){ .x = -25, .y = 80, .z = -31, .color = { 255, 240, 225 }, .radius = 123 };
    node.info = &light;
    play.lightCtx.listHead = &node;
    boxes[0] = (WaterBox){ .xMin = -100, .ySurface = -40, .zMin = -200, .xLength = 400, .zLength = 300, .room = 0 };
    boxes[1] = boxes[0];
    boxes[1].room = 1;
    boxes[2] = boxes[0];
    boxes[2].ySurface = -32000;
    header.numWaterBoxes = 3;
    header.waterBoxes = boxes;
    play.colCtx.colHeader = &header;
    Step();
    assert(Draw() == 9 && Lo(commands[0]) == 65535 && commands[0].words.w1 == 1);
    assert(Lo(commands[1]) == (u16)-10 && commands[1].words.w1 == 0xffec001eu);
    assert(Field(commands[3]) == 31 && commands[3].words.w1 == 0xffe70050u);
    assert(Field(commands[4]) == 32 && commands[4].words.w1 == 0xffe1007bu);
    assert(Field(commands[5]) == 33 && commands[5].words.w1 == 0xfff0e1u);
    assert(Field(commands[6]) == 34 && (s32)commands[6].words.w1 == -40);
    assert(Field(commands[7]) == 35 && Lo(commands[7]) == 400 && (s32)commands[7].words.w1 == -100);
    assert(Field(commands[8]) == 36 && Lo(commands[8]) == 300 && (s32)commands[8].words.w1 == -200);
    // The native clock changes visual density without advancing the pulse clock.
    gSaveContext.dayTime = 0x8000; // Noon.
    assert(Draw() == 9 && (Lo(commands[0]) & 255) == 46 && commands[0].words.w1 == 1);
    gSaveContext.dayTime = 0x4000; // Dawn.
    assert(Draw() == 9 && Lo(commands[0]) == 65535 && commands[0].words.w1 == 1);
    gSaveContext.dayTime = 0;
    player.meleeWeaponState = 1;
    Step();
    assert(Draw() == 10 && Field(commands[6]) == 37 && Lo(commands[6]) == 105);
    assert(commands[6].words.w1 == commands[0].words.w1);
    DynamicFog_Update(&play);
    assert(Draw() == 10);
    Step();
    assert(Draw() == 9); // held swing must not repeat event
    player.meleeWeaponState = 0;
    player.stateFlags1 = PLAYER_STATE1_CHARGING_SPIN_ATTACK;
    Step();
    player.meleeWeaponState = 1;
    player.stateFlags1 = 0;
    Step();
    assert(Draw() == 10 && Lo(commands[6]) == 255);
    play.roomCtx.curRoom.num = 2;
    Step();
    assert(Draw() == 6 && commands[0].words.w1 == 1);
    play.roomCtx.curRoom.num = 0;
    frozen = 1;
    season = 3;
    Step();
    assert(Draw() == 9 && (Lo(commands[0]) >> 8) == 0 && Field(commands[6]) == 34 && Lo(commands[6]) == 1);
    season = 1;
    frozen = 0;
    play.sceneNum = SCENE_ICE_CAVERN;
    play.envCtx.indoors = 1;
    gSaveContext.dayTime = 0x8000;
    Step();
    assert(Draw() == 9 && Lo(commands[2]) == 6 && Lo(commands[0]) == 255);
    play.sceneNum = SCENE_FOREST_TEMPLE;
    Step();
    assert(Draw() == 0);
    play.sceneNum = SCENE_ICE_CAVERN;
    Step();
    camera.unk_14C = 0x100;
    Step();
    assert(Draw() == 0);
    camera.unk_14C = 0;
    fogOption = 0;
    Step();
    assert(Draw() == 0);
    fogOption = 1;
    fogDensity = 0;
    Step();
    assert(Draw() == 0);
    puts("PASS OoT interactive fog host: independent option, signed receiver/light packets, day/night density and "
         "attack edges");
    // Share one capture while retaining independent effect selection.
    environment = 1;
    fogOption = 0;
    Step();
    assert(Draw() == 10 && Lo(commands[3]) == (1024u | 3u)); // native lamps and AO only
    assert(Lo(commands[2]) == 6u && (Lo(commands[0]) >> 8) == 0);
    play.envCtx.indoors = 0;
    play.sceneNum = SCENE_LOST_WOODS;
    season = 0;
    strength = 75;
    Step();
    assert(Draw() == 10 && (Lo(commands[0]) & 255) == 1);
    assert(Field(commands[3]) == FIELD_ENVIRONMENT && Lo(commands[3]) == (1024u | 639u));
    assert(commands[3].words.w1 == ((75u << 24) | 0x8000u));
    assert(Field(commands[4]) == 31 && Field(commands[7]) == 34);
    fogOption = 1;
    fogDensity = 100;
    assert(Draw() == 10 && (Lo(commands[0]) & 255) == 46 && Lo(commands[3]) == 639u);
    dry = 1;
    assert(Draw() == 10 && !(Lo(commands[3]) & 4u));
    dry = 0;
    frozen = 1;
    season = 3;
    assert(Draw() == 10 && !(Lo(commands[3]) & 4u) && Lo(commands[7]) == 1);
    frozen = 0;
    season = 1;
    play.sceneNum = SCENE_DESERT_COLOSSUS;
    Step();
    assert(Draw() == 10 && (Lo(commands[3]) & (1024u | 128u)) == 128u);
    assert((Lo(commands[2]) & FIELD_FOG_HEIGHT_MASK) == (35u << FIELD_FOG_HEIGHT_SHIFT));
    height = 100;
    strike = 22;
    assert(Draw() == 10 && Lo(commands[2]) == ((22u << FIELD_STORM_SHIFT) | FIELD_FOG_STORM));
    stormOption = 0;
    assert(Draw() == 10 && Lo(commands[2]) == (22u << FIELD_STORM_SHIFT));
    stormOption = 1;
    height = 2;
    strike = 0;
    assert(Draw() == 10 && Lo(commands[2]) == (65u << FIELD_FOG_HEIGHT_SHIFT));
    height = 65;
    strength = 0;
    Step();
    assert(Draw() == 9); // independent fog over a rain-exposed desert
    play.sceneNum = SCENE_GERUDOS_FORTRESS;
    Step();
    assert(Draw() == 9);
    play.sceneNum = SCENE_MARKET_DAY;
    play.envCtx.indoors = 1;
    Step();
    assert(Draw() == 9); // exterior with native indoor lighting
    strength = 100;
    play.sceneNum = SCENE_ZORAS_DOMAIN;
    play.envCtx.indoors = 1;
    Step();
    assert(Draw() == 10 && Lo(commands[3]) == (1024u | 7u));
    play.sceneNum = SCENE_FOREST_TEMPLE;
    Step();
    strike = 31;
    assert(Draw() == 10 && Lo(commands[3]) == (1024u | 7u) && Lo(commands[2]) == 0u && (Lo(commands[0]) >> 8) == 0);
    actorLights = FIELD_EMITTER_MAGIC;
    Step();
    assert(Draw() == 10 && Lo(commands[0]) == 1 && Lo(commands[3]) == (1024u | 7u | FIELD_EMITTER_MAGIC));
    play.sceneNum = SCENE_ICE_CAVERN;
    actorLights = FIELD_EMITTER_MASK;
    fogOption = 0;
    Step();
    assert(Draw() == 10 && Lo(commands[3]) == (1024u | 3u | FIELD_EMITTER_MASK));
    fogOption = 1;
    Step();
    assert(Draw() > 4 && Lo(commands[3]) == (3u | FIELD_EMITTER_MASK));
    play.transitionTrigger = 1;
    Step();
    assert(Draw() == 0);
    puts("PASS OoT indoor lamp and actor lighting, exterior fog height, native storm, all groups, cavern mist and "
         "transition reset");
    puts("PASS OoT environmental host with and without fog, seasonal guards, forest, desert and Domain");
    return 0;
}
