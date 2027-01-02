#include "global.h"
#include "fast/FieldSurfaceMaterial.h"
#include "render/FieldWetContactHost.h"

extern int MMWetSurface_FootContact(PlayState* play, Player* player);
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
static int buildings, lens, environment, strength, lamps, disableEffects;
static int option, density, suppress, season, fogOption, fogDensity, savedSummer;
static u32 storm;
static PlayState play;
static Player player;
static Camera camera;
static LightInfo info[8];
static LightNode nodes[8];
static Gfx commands[160];
static CollisionHeader fogCollision;
static WaterBox fogBoxes[3];

static unsigned actorLights, flash;
static int measure;
int32_t CVarGetInteger(const char* name, int32_t fallback) {
    if (strcmp(name, "gEnhancements.FieldWater.Measure") == 0)
        return measure;
    if (strcmp(name, FIELD_ENV_CVAR("Enabled")) == 0)
        return environment;
    if (strcmp(name, FIELD_ENV_CVAR("Strength")) == 0)
        return strength;
    if (!strcmp(name, FIELD_ENV_CVAR("FireArrows")))
        return (actorLights & FIELD_EMITTER_FIRE) != 0;
    if (!strcmp(name, FIELD_ENV_CVAR("Magic")))
        return (actorLights & FIELD_EMITTER_MAGIC) != 0;
    if (!strcmp(name, FIELD_ENV_CVAR("Fairies")))
        return (actorLights & FIELD_EMITTER_FAIRY) != 0;
    if (!strcmp(name, FIELD_ENV_CVAR("Forms")))
        return (actorLights & FIELD_EMITTER_FORM) != 0;
    if (disableEffects && strncmp(name, FIELD_ENV_CVAR(""), sizeof(FIELD_ENV_CVAR("")) - 1) == 0)
        return 0;
    if (strcmp(name, FIELD_ENV_CVAR("Lamps")) == 0)
        return lamps;
    if (strcmp(name, FIELD_WET_BUILDINGS_CVAR) == 0)
        return buildings;
    if (strcmp(name, FIELD_RAIN_LENS_CVAR) == 0)
        return lens;
    if (strcmp(name, MM_WET_SURFACE_CVAR) == 0)
        return option;
    if (strcmp(name, MM_DYNAMIC_FOG_CVAR) == 0)
        return fogOption;
    if (strcmp(name, MM_DYNAMIC_FOG_DENSITY_CVAR) == 0)
        return fogDensity;
    return fallback;
}
// The separate scope fixture exercises the actual weather policy; this
// native wire-packet fixture supplies its independent rain exposure result.
int MMWeather_IsRainExposed(const PlayState* p) {
    return p && p->sceneId != SCENE_SONCHONOIE && gSaveContext.gameMode == GAMEMODE_NORMAL &&
           p->gameOverCtx.state == GAMEOVER_INACTIVE && (p->skyboxId == SKYBOX_NORMAL_SKY || p->skyboxId == SKYBOX_3) &&
           !p->envCtx.skyboxDisabled && GET_ACTIVE_CAM(p) && !(GET_ACTIVE_CAM(p)->stateFlags & CAM_STATE_UNDERWATER);
}
int MMWeather_SeasonForPlay(const PlayState* p) {
    return season;
}
u8 Seasons_SeasonCount(void) {
    return savedSummer ? 4 : 0;
}
u8 Seasons_GetSeason(void) {
    return savedSummer ? SEASON_SUMMER : SEASON_OFF;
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
u16 MmStormLight(const PlayState* play) {
    (void)play;
    return flash;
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
    buildings = lens = environment = disableEffects = 0;
    strength = 100;
    lamps = 1;
    fogOption = 0;
    fogDensity = 85;
    density = suppress = 0;
    season = -1;
    storm = STORM_STATE_OFF;
    gSaveContext.gameMode = GAMEMODE_NORMAL;
    gSaveContext.save.time = 0;
    play.sceneId = SCENE_ICHIBA;
    play.roomCtx.curRoom.num = 0;
    play.roomCtx.prevRoom.num = -1;
    play.skyboxId = SKYBOX_NORMAL_SKY;
    play.activeCamId = 0;
    play.cameraPtrs[0] = &camera;
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    player.actor.floorHeight = -123.2f;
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
            (Lo(commands[1]) & 255) == (option && (play.sceneId == SCENE_33ZORACITY || play.sceneId == SCENE_31MISAKI ||
                                                   play.sceneId == SCENE_35TAKI)
                                            ? 6
                                        : MMFieldEffects_IsClockTown(play.sceneId) ? 1
                                                                                   : 2));
    MMWetSurface_End(&cursor);
    MMWetSurface_Draw(&cursor);
    REQUIRE(Field(cursor[-2]) == 17 && Field(cursor[-1]) == 18);
    return cursor - commands;
}

static int DrawFog(void) {
    Gfx* cursor = commands;
    memset(commands, 0, sizeof(commands));
    if (!MMDynamicFog_Begin(&play, &cursor)) {
        REQUIRE(cursor == commands);
        return 0;
    }
    REQUIRE(Field(commands[0]) == 26 && Field(commands[1]) == 27 && Field(commands[2]) == 28);
    REQUIRE((Lo(commands[2]) & 7u) == (season == SEASON_WINTER ? 3u : 1u) &&
            commands[2].words.w1 == (((u32)(u16)play.sceneId << 16) | (u16)play.roomCtx.curRoom.num));
    MMDynamicFog_End(&cursor);
    MMDynamicFog_Draw(&cursor);
    REQUIRE(Field(cursor[-2]) == 29 && Field(cursor[-1]) == 30);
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

static void TestPerformanceLog(void) {
    Init();
    option = 0;
    const int routes[] = { SCENE_ICHIBA, SCENE_31MISAKI, SCENE_24KEMONOMITI, SCENE_26SARUNOMORI };
    for (unsigned i = 0; i < sizeof(routes) / sizeof(*routes); ++i) {
        play.sceneId = routes[i];
        Gfx* cursor = commands;
        measure = 0;
        REQUIRE(!MMWetSurface_Begin(&play, &cursor) && cursor == commands);
        measure = 1;
        REQUIRE(!MMWetSurface_Begin(&play, &cursor) && cursor == commands + 1);
        REQUIRE(Field(commands[0]) == 9 && Lo(commands[0]) == 512 && Tick() == (u32)play.sceneId);
        play.pauseCtx.state = PAUSE_STATE_MAIN;
        REQUIRE(!MMWetSurface_Begin(&play, &cursor) && cursor == commands + 1);
        play.pauseCtx.state = PAUSE_STATE_OFF;
        play.roomCtx.curRoom.num = -1;
        REQUIRE(!MMWetSurface_Begin(&play, &cursor) && cursor == commands + 1);
        play.roomCtx.curRoom.num = 0;
    }
    measure = 0;
    puts("PASS opt-in MM timing packet for Clock Town, coast, road and woods, pause and room guards");
}

int main(void) {
    TestPerformanceLog();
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
    player.actor.floorHeight = NAN;
    player.actor.world.pos.y = 13;
    REQUIRE(Draw() == 16 && (s32)commands[1].words.w1 == 13);
    player.actor.world.pos.y = NAN;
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
    REQUIRE(Draw() == 4 && (Lo(commands[1]) & 255) == 2 && Wet() > 0);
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
    buildings = lens = 0;
    Step(1);
    REQUIRE(Draw() == 4);
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = NULL;
    REQUIRE(Draw() == 0);
    MMWetSurface_Reset();
    REQUIRE(Draw() == 0);

    // Naturally damp indoor Hall and contact packets need no rain, no
    // skybox and no camera motion. Only actual puddle hits replace SFX.
    Init();
    play.sceneId = SCENE_33ZORACITY;
    play.skyboxId = SKYBOX_NONE;
    play.envCtx.skyboxDisabled = true;
    Step(1);
    REQUIRE(Draw() == 4 && Rain() == 0 && Wet() >= 178 && Lo(commands[1]) == 6);
    player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    player.actor.floorBgId = BGCHECK_SCENE;
    player.floorSfxOffset = NA_SE_PL_WALK_CONCRETE - SFX_FLAG;
    player.actor.world.pos.y = player.actor.floorHeight;
    int found = 0;
    for (int x = -240; x <= 240 && !found; x += 20) {
        for (int z = -240; z <= 240 && !found; z += 20) {
            if (!FieldWetContact_Puddle(x, z, Wet(), 0))
                continue;
            player.actor.shape.feetPos[0] = player.actor.shape.feetPos[1] = (Vec3f){ x, player.actor.floorHeight, z };
            player.actor.world.pos = player.actor.shape.feetPos[0];
            found = 1;
        }
    }
    REQUIRE(found);
    REQUIRE(MMWetSurface_FootContact(&play, &player));
    REQUIRE(!MMWetSurface_FootContact(&play, &player));
    REQUIRE(Draw() == 6 && Field(commands[2]) == FIELD_WET_CONTACT && Lo(commands[2]) == 0 &&
            Field(commands[3]) == FIELD_WET_CONTACT_HEIGHT && Lo(commands[3]) == 0 &&
            (s32)commands[3].words.w1 == (s32)player.actor.floorHeight);
    Step(1);
    REQUIRE(Draw() == 6 && Lo(commands[2]) == 1);
    player.actor.bgCheckFlags = BGCHECKFLAG_GROUND | BGCHECKFLAG_WATER;
    REQUIRE(!MMWetSurface_FootContact(&play, &player));
    Step(FIELD_WET_CONTACT_LIFETIME);
    REQUIRE(Draw() == 4);
    play.sceneId = SCENE_BANDROOM;
    Step(1);
    REQUIRE(Draw() == 0); // not a blanket indoor material pass

    // Fog-only mode, native lights and bounded collision water packets.
    Init();
    option = 0;
    fogOption = 1;
    fogDensity = 100;
    density = 60;
    player.actor.world.pos = (Vec3f){ -10.f, -20.f, 30.f };
    AddLight(0, LIGHT_POINT_GLOW, -25, 80, -31, 123, 255, 240, 225);
    memset(&fogCollision, 0, sizeof(fogCollision));
    memset(fogBoxes, 0, sizeof(fogBoxes));
    fogBoxes[0].minPos = (Vec3s){ -100, -40, -200 };
    fogBoxes[0].xLength = 400;
    fogBoxes[0].zLength = 300;
    fogBoxes[1] = fogBoxes[0];
    fogBoxes[1].properties = 1 << 13; // unrelated room
    fogBoxes[2] = fogBoxes[0];
    fogBoxes[2].properties = WATERBOX_FLAG_19;
    fogCollision.numWaterBoxes = 3;
    fogCollision.waterBoxes = fogBoxes;
    play.colCtx.colHeader = &fogCollision;
    Step(1);
    REQUIRE(Draw() == 0); // wetness option remains genuinely off
    REQUIRE(DrawFog() == 11 && Lo(commands[0]) == 65535 && Tick() == 1);
    REQUIRE(Lo(commands[1]) == (u16)-10 && commands[1].words.w1 == 0xffec001eu);
    REQUIRE(Field(commands[3]) == 31 && commands[3].words.w1 == 0xffe70050u);
    REQUIRE(Field(commands[4]) == 32 && commands[4].words.w1 == 0xffe1007bu);
    REQUIRE(Field(commands[5]) == 33 && commands[5].words.w1 == 0xfff0e1u);
    REQUIRE(Field(commands[6]) == 34 && (s32)commands[6].words.w1 == -40);
    REQUIRE(Field(commands[7]) == 35 && Lo(commands[7]) == 400 && (s32)commands[7].words.w1 == -100);
    REQUIRE(Field(commands[8]) == 36 && Lo(commands[8]) == 300 && (s32)commands[8].words.w1 == -200);
    // Sunlight suppresses the visual density while the native effect clock stays unchanged.
    gSaveContext.save.time = 0x8000; // Noon.
    REQUIRE(DrawFog() == 11 && (Lo(commands[0]) & 255) == 46 && Tick() == 1);
    gSaveContext.save.time = 0x4000; // Dawn.
    REQUIRE(DrawFog() == 11 && Lo(commands[0]) == 65535 && Tick() == 1);
    gSaveContext.save.time = 0;
    player.meleeWeaponState = 1;
    Step(1);
    REQUIRE(DrawFog() == 12 && Field(commands[6]) == 37 && Lo(commands[6]) == 105);
    REQUIRE(commands[6].words.w1 == Tick());
    MMWetSurface_Update(&play); // repeated update/draw emits same stable pulse id
    REQUIRE(DrawFog() == 12 && Field(commands[6]) == 37);
    Step(1);
    REQUIRE(DrawFog() == 11); // no second pulse during the same swing
    player.meleeWeaponState = 0;
    player.stateFlags1 = PLAYER_STATE1_CHARGING_SPIN_ATTACK;
    Step(1);
    player.meleeWeaponState = 1;
    player.stateFlags1 = 0;
    Step(1);
    REQUIRE(DrawFog() == 12 && Field(commands[6]) == 37 && Lo(commands[6]) == 255);
    const u32 fogTick = Tick();
    play.pauseCtx.state = PAUSE_STATE_MAIN;
    Step(5);
    REQUIRE(DrawFog() == 12 && Tick() == fogTick);
    play.pauseCtx.state = PAUSE_STATE_OFF;
    play.roomCtx.curRoom.num = 2;
    Step(1);
    REQUIRE(DrawFog() == 8 && Tick() == 1); // no old pulse and no unrelated boxes
    season = SEASON_WINTER;
    play.roomCtx.curRoom.num = 0;
    Step(1);
    REQUIRE(DrawFog() == 11 && Rain() == 0 && Field(commands[6]) == 34 && Lo(commands[6]) == 1);
    camera.stateFlags = CAM_STATE_UNDERWATER;
    Step(1);
    REQUIRE(DrawFog() == 0);
    camera.stateFlags = 0;
    fogDensity = 0;
    Step(1);
    REQUIRE(DrawFog() == 0);
    fogDensity = 100;
    fogOption = 0;
    Step(1);
    REQUIRE(DrawFog() == 0);
    puts("PASS MM interactive fog host: independent option, signed player/water/light packets, scoped clock and attack "
         "edges");

    // Verify the environment-only packet, East Clock Town hint, and the same
    // native light and coverage stream with fog and wetness disabled.
    Init();
    option = 0;
    environment = 1;
    strength = 250;
    play.sceneId = SCENE_TOWN;
    gSaveContext.save.time = 0x9234;
    AddLight(0, LIGHT_POINT_GLOW, -25, 80, -31, 123, 255, 240, 225);
    Step(1);
    REQUIRE(Draw() == 0 && DrawFog() == 9 && Wet() == 1);
    REQUIRE(Field(commands[3]) == FIELD_ENVIRONMENT && Lo(commands[3]) == (2048 | 1024 | 327));
    REQUIRE(commands[3].words.w1 == ((100u << 24) | (4u << 16) | 0x9234u));
    REQUIRE(Field(commands[4]) == 31 && commands[4].words.w1 == 0xffe70050u);
    lamps = 0;
    REQUIRE(DrawFog() == 9 && Lo(commands[3]) == (1024 | 326));
    lamps = 1;
    disableEffects = 1;
    REQUIRE(DrawFog() == 0);
    fogOption = 1;
    REQUIRE(DrawFog() == 8 && Field(commands[3]) == 31);
    disableEffects = 0;
    REQUIRE(DrawFog() == 9 && Lo(commands[3]) == (2048 | 327) && Wet() > 1);
    play.sceneId = SCENE_00KEIKOKU;
    season = SEASON_SUMMER;
    Step(1);
    REQUIRE(DrawFog() == 9 && Lo(commands[3]) == 967);
    season = SEASON_WINTER;
    REQUIRE(DrawFog() == 9 && Lo(commands[3]) == 835);
    season = SEASON_AUTUMN;
    play.sceneId = SCENE_26SARUNOMORI;
    Step(1);
    REQUIRE(DrawFog() == 9 && Lo(commands[3]) == 639);
    play.sceneId = SCENE_22DEKUCITY;
    Step(1);
    REQUIRE(DrawFog() == 9 && Lo(commands[3]) == 839);
    play.sceneId = SCENE_20SICHITAI;
    Step(1);
    REQUIRE(DrawFog() == 9 && Lo(commands[3]) == 639); // toxic liquid + woodland effects
    play.sceneId = SCENE_20SICHITAI2;
    Step(1);
    REQUIRE(DrawFog() == 9 && Lo(commands[3]) == 639);
    season = SEASON_SUMMER;
    savedSummer = 1;
    play.colCtx.colHeader = &fogCollision;
    play.roomCtx.curRoom.num = 0;
    Step(1);
    REQUIRE(DrawFog() == 9 && (Lo(commands[3]) & (4 | 8 | 16 | 32)) == (8 | 16 | 32));
    play.sceneId = SCENE_20SICHITAI;
    Step(1);
    REQUIRE(DrawFog() == 9 && (Lo(commands[3]) & (4 | 8 | 16 | 32)) == (8 | 16 | 32));
    savedSummer = 0;
    play.colCtx.colHeader = NULL;
    season = SEASON_AUTUMN;
    fogOption = 0;
    camera.stateFlags = CAM_STATE_UNDERWATER;
    Step(1);
    REQUIRE(DrawFog() == 0);
    camera.stateFlags = 0;
    strength = 0;
    Step(1);
    REQUIRE(DrawFog() == 0);
    strength = 100;
    actorLights = FIELD_EMITTER_FAIRY | FIELD_EMITTER_FORM;
    play.sceneId = SCENE_SONCHONOIE;
    Step(1);
    flash = 31;
    REQUIRE(DrawFog() == 9 && Lo(commands[0]) == 1 && Lo(commands[3]) == (1024 | 7 | actorLights));
    REQUIRE(Lo(commands[2]) == 1 && Field(commands[4]) == 31);
    play.sceneId = SCENE_KAIZOKU;
    fogOption = 1;
    Step(1);
    REQUIRE(DrawFog() == 9 &&
            Lo(commands[2]) == (1u | (35u << FIELD_FOG_HEIGHT_SHIFT) | FIELD_FOG_STORM | (31u << FIELD_STORM_SHIFT)));
    flash = 0;
    fogOption = 0;
    actorLights = FIELD_EMITTER_MASK;
    play.sceneId = SCENE_TOWN;
    Step(1);
    REQUIRE(DrawFog() == 9 && (Lo(commands[3]) & FIELD_EMITTER_MASK) == FIELD_EMITTER_MASK);
    camera.stateFlags = CAM_STATE_UNDERWATER;
    Step(1);
    REQUIRE(DrawFog() == 0);
    actorLights = 0;
    puts("PASS MM dry Mayor interior with room lamps, expanded exterior mist, native storm and independent source "
         "controls, exterior and underwater");
    puts("PASS MM environment-only and combined capture, East Clock Town hint, season and camera gates");

    // Building wetness and rain lens are independent of ground puddles.
    Init();
    option = 0;
    buildings = 1;
    lens = 1;
    density = 45;
    Step(100);
    REQUIRE(Draw() == 4 && Wet() > 0 && (Lo(commands[1]) & FIELD_WET_BUILDINGS) &&
            !(Lo(commands[1]) & FIELD_WET_GROUND));
    for (int i = 0; i < 5; ++i) {
        play.sceneId = districts[i];
        Step(100);
        REQUIRE(MMFieldEffects_IsClockTown(play.sceneId) && MMFieldEffects_IsOutdoorScene(play.sceneId));
        REQUIRE(Draw() == 4 && Wet() > 0 && (Lo(commands[1]) & 255) == 1 && (Lo(commands[1]) & FIELD_WET_EXPLICIT) &&
                (Lo(commands[1]) & FIELD_WET_BUILDINGS) && !(Lo(commands[1]) & FIELD_WET_GROUND));
    }
    puts("PASS independent building wetness packet in all four Clock Town districts and Laundry Pool");
    for (int i = 0; i < 3; ++i) {
        const s16 expanded[] = { SCENE_KAIZOKU, SCENE_CASTLE, SCENE_OKUJOU };
        play.sceneId = expanded[i];
        Step(100);
        REQUIRE(!MMFieldEffects_IsOutdoorScene(play.sceneId));
        REQUIRE(Draw() == 4 && Wet() > 0 && (Lo(commands[1]) & 255) == 2 && (Lo(commands[1]) & FIELD_WET_BUILDINGS) &&
                !(Lo(commands[1]) & FIELD_WET_GROUND));
    }
    puts("PASS separately rain-exposed Pirates' Fortress, Ikana Castle and Clock Tower rooftop packets");
    Gfx* expandedLens = commands;
    play.state.frames = 413;
    MMRainLens_Draw(&play, &expandedLens);
    REQUIRE(expandedLens == commands + 1 && Field(commands[0]) == FIELD_RAIN_LENS && commands[0].words.w1 == 413);
    play.sceneId = SCENE_TOWN;
    Step(100);
    Gfx* lensCursor = commands;
    MMRainLens_Draw(&play, &lensCursor);
    REQUIRE(lensCursor == commands + 1 && Field(commands[0]) == FIELD_RAIN_LENS);
    lens = 0;
    lensCursor = commands;
    MMRainLens_Draw(&play, &lensCursor);
    REQUIRE(lensCursor == commands);
    buildings = 0;
    Step(1);
    REQUIRE(Draw() == 0);
    buildings = lens = 1;
    play.sceneId = SCENE_INSIDETOWER;
    play.skyboxId = SKYBOX_NONE;
    play.envCtx.skyboxDisabled = true;
    Step(1);
    REQUIRE(Draw() == 0);
    lensCursor = commands;
    MMRainLens_Draw(&play, &lensCursor);
    REQUIRE(lensCursor == commands);
    puts("PASS MM wet surface host: rain presentation, accumulated wetness and drying, pause/replay, light packets and "
         "floor scope, scene resets");
    return 0;
}
