#include "global.h"
#include "2s2h/Enhancements/Graphics/MMWetSurface.h"
#include "2s2h/Enhancements/Audio/MMWeather.h"
#include "2s2h/Enhancements/Graphics/MMFieldEffects.h"
#include "mods/extended_inventory.h"
#include "test_require.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <math.h>
#include <string.h>

SaveContext gSaveContext;
static RegEditor regs;
RegEditor* gRegEditor = &regs;
static int option, density, suppress, season;
static u32 storm;
static PlayState play;
static Actor player;
static Camera camera;
static LightInfo info[8];
static LightNode nodes[8];
static Gfx commands[32];

int32_t CVarGetInteger(const char* name, int32_t fallback) {
    return strcmp(name, MM_WET_SURFACE_CVAR) == 0 ? option : fallback;
}
int MMWeather_SeasonForPlay(const PlayState* p) {
    return season;
}
int MMWeather_IsWinterWater(const PlayState* p) {
    return season == SEASON_WINTER;
}
int MMWeather_RainDensity(void) {
    return density;
}
int MMWeather_SeasonClearsRain(void) {
    return suppress;
}
u32 Environment_GetStormState(PlayState* p) {
    return storm;
}

static void Init(void) {
    memset(&play, 0, sizeof(play));
    memset(&player, 0, sizeof(player));
    memset(&camera, 0, sizeof(camera));
    memset(&regs, 0, sizeof(regs));
    memset(info, 0, sizeof(info));
    memset(nodes, 0, sizeof(nodes));
    option = 1;
    density = suppress = 0;
    season = -1;
    storm = STORM_STATE_OFF;
    gSaveContext.gameMode = GAMEMODE_NORMAL;
    play.sceneId = SCENE_ICHIBA;
    play.roomCtx.curRoom.num = 0;
    play.skyboxId = SKYBOX_NORMAL_SKY;
    play.activeCamId = 0;
    play.cameraPtrs[0] = &camera;
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player;
    player.floorHeight = -123.2f;
    R_UPDATE_RATE = 3;
    MMWetSurface_Reset();
}

static int Field(Gfx g) {
    return (g.words.w0 >> 16) & 255;
}
static int Lo(Gfx g) {
    return g.words.w0 & 65535;
}
static int Wet(void) {
    return Lo(commands[0]) & 255;
}
static int Rain(void) {
    return Lo(commands[0]) >> 8;
}
static u32 Tick(void) {
    return commands[0].words.w1;
}

static int Draw(void) {
    Gfx* cursor = commands;
    memset(commands, 0, sizeof(commands));
    if (!MMWetSurface_Begin(&play, &cursor)) {
        REQUIRE(cursor == commands);
        return 0;
    }
    REQUIRE((commands[0].words.w0 >> 24) == G_FIELD_GRASS);
    REQUIRE(Field(commands[0]) == 13 && Field(commands[1]) == 19 &&
            Lo(commands[1]) == (MMFieldEffects_IsClockTown(play.sceneId) ? 1 : 2));
    MMWetSurface_End(&cursor);
    MMWetSurface_Draw(&cursor);
    REQUIRE(Field(cursor[-2]) == 17 && Field(cursor[-1]) == 18);
    return cursor - commands;
}

static void Step(int n) {
    while (n--) {
        play.gameplayFrames++;
        MMWetSurface_Update(&play);
    }
}

static void AddLight(int index, u8 type, s16 x, s16 y, s16 z, s16 radius, u8 red, u8 green, u8 blue) {
    info[index].type = type;
    info[index].params.point = (LightPoint){ x, y, z, { red, green, blue }, 0, radius };
    nodes[index].info = &info[index];
    nodes[index].next = index ? &nodes[index - 1] : NULL;
    play.lightCtx.listHead = &nodes[index];
}

int main(void) {
    Init();
    Step(1);
    REQUIRE(Draw() == 0); // dry and unlit
    density = 60;
    Step(1);
    REQUIRE(Draw() == 4 && Rain() == 255 && Wet() > 0 && Wet() < 6);
    REQUIRE((s32)commands[1].words.w1 == -123);
    const u32 tick = Tick();
    const int first = Wet();
    // Repeated draws and updates of the same frame must not advance animation.
    MMWetSurface_Update(&play);
    REQUIRE(Draw() == 4 && Tick() == tick && Wet() == first);
    Step(30);
    REQUIRE(Draw() == 4 && Wet() > first + 60 && Wet() < 255);
    // Pause and debug pause hold accumulation and animation even if the rain option changes.
    const int held = Wet();
    const u32 heldTick = Tick();
    play.pauseCtx.state = PAUSE_STATE_MAIN;
    density = 0;
    Step(10);
    REQUIRE(Draw() == 4 && Wet() == held && Tick() == heldTick && Rain() == 255);
    play.pauseCtx.state = PAUSE_STATE_OFF;
    IREG(72) = 1;
    Step(5);
    REQUIRE(Draw() == 4 && Wet() == held && Tick() == heldTick);
    IREG(72) = 0;
    Step(20);
    REQUIRE(Draw() == 4 && Rain() == 0 && Wet() < held && Wet() >= held - 10);
    Step(1000);
    REQUIRE(Draw() == 0);

    // Respect the native storm presentation, season suppression, snow and SOS.
    play.envCtx.precipitation[PRECIP_RAIN_CUR] = 30;
    Step(1);
    REQUIRE(Draw() == 0);
    storm = STORM_STATE_ON;
    Step(1);
    REQUIRE(Draw() == 4 && Rain() == 127);
    suppress = 1;
    Step(1);
    REQUIRE(Draw() == 4 && Rain() == 0);
    density = 45;
    Step(1);
    REQUIRE(Draw() == 4 && Rain() == 191); // explicit/seasonal presentation override
    density = 0;
    suppress = 0;
    play.envCtx.precipitation[PRECIP_SNOW_CUR] = 1;
    Step(1);
    REQUIRE(Draw() == 4 && Rain() == 0);
    play.envCtx.precipitation[PRECIP_SNOW_CUR] = 0;
    storm = STORM_STATE_OFF;
    play.envCtx.precipitation[PRECIP_SOS_MAX] = 30;
    Step(1);
    REQUIRE(Draw() == 4 && Rain() == 127);

    // Verify exact wire packets with signed native fairy coordinates, true color/radius,
    // four-light cap, deduplication, glow priority and no directional/far/zero light.
    Init();
    AddLight(0, LIGHT_POINT_GLOW, -25, 80, -31, 123, 255, 240, 225);
    AddLight(1, LIGHT_POINT_NOGLOW, -25, 80, -31, 123, 255, 240, 225); // duplicate
    AddLight(2, LIGHT_POINT_NOGLOW, 10, 5, 6, 200, 12, 30, 40);
    AddLight(3, LIGHT_POINT_GLOW, 11, 6, 7, 180, 8, 16, 30);
    AddLight(4, LIGHT_POINT_GLOW, 100, 60, 70, 0, 1, 2, 3);
    AddLight(5, LIGHT_DIRECTIONAL, 1, 2, 3, 4, 5, 6, 7);
    AddLight(6, LIGHT_POINT_GLOW, 30000, 30000, 30000, 150, 50, 60, 70);
    AddLight(7, LIGHT_POINT_NOGLOW, 20, 10, 10, 180, 50, 60, 70);
    Step(1);
    REQUIRE(Draw() == 16 && Wet() == 0 && Rain() == 0);
    REQUIRE(Field(commands[2]) == 14 && Lo(commands[2]) == 0 && commands[2].words.w1 == 0x000b0006u);
    REQUIRE(Field(commands[5]) == 14 && Lo(commands[5]) == 1 && commands[5].words.w1 == 0xffe70050u);
    REQUIRE(Field(commands[6]) == 15 && commands[6].words.w1 == 0xffe1007bu);
    REQUIRE(Field(commands[7]) == 16 && commands[7].words.w1 == 0x00fff0e1u);
    info[0].params.point.x = -20;
    info[1].params.point.x = -20;
    Step(1);
    REQUIRE(Draw() == 16 && commands[5].words.w1 == 0xffec0050u);
    player.floorHeight = NAN;
    player.world.pos.y = 13;
    REQUIRE(Draw() == 16 && (s32)commands[1].words.w1 == 13);
    player.world.pos.y = NAN;
    REQUIRE(Draw() == 0);

    // Scope must strictly exclude indoor, submerged, transition, disabled option,
    // story and missing player. All five Clock Town scenes and reviewed outdoor areas work.
    Init();
    density = 60;
    const s16 districts[] = { SCENE_TOWN, SCENE_ICHIBA, SCENE_BACKTOWN, SCENE_CLOCKTOWER, SCENE_ALLEY };
    for (int i = 0; i < 5; ++i) {
        play.sceneId = districts[i];
        Step(1);
        REQUIRE(Draw() == 4 && Wet() < 6 && Tick() == 1);
    }
    Step(100);
    REQUIRE(Draw() == 4 && Wet() == 255);
    play.roomCtx.curRoom.num++;
    Step(1);
    REQUIRE(Draw() == 4 && Wet() < 6 && Tick() == 1);
    play.sceneId = SCENE_00KEIKOKU;
    Step(1);
    REQUIRE(Draw() == 4 && Lo(commands[1]) == 2 && Wet() > 0);
    season = SEASON_WINTER;
    Step(1);
    REQUIRE(Draw() == 0);
    season = -1;
    play.sceneId = SCENE_INSIDETOWER;
    Step(1);
    REQUIRE(Draw() == 0);
    play.sceneId = SCENE_TOWN;
    camera.stateFlags = CAM_STATE_UNDERWATER;
    Step(1);
    REQUIRE(Draw() == 0);
    camera.stateFlags = 0;
    play.transitionTrigger = TRANS_TRIGGER_START;
    Step(1);
    REQUIRE(Draw() == 0);
    play.transitionTrigger = TRANS_TRIGGER_OFF;
    play.skyboxId = SKYBOX_NONE;
    Step(1);
    REQUIRE(Draw() == 0);
    play.skyboxId = SKYBOX_NORMAL_SKY;
    option = 0;
    Step(1);
    REQUIRE(Draw() == 0);
    option = 1;
    Step(1);
    REQUIRE(Draw() == 4);
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = NULL;
    REQUIRE(Draw() == 0);
    MMWetSurface_Reset();
    REQUIRE(Draw() == 0);

    puts("PASS MM wet surface host: rain presentation, accumulated wetness and drying, pause/replay, light packets and "
         "floor scope, scene resets");
    return 0;
}
