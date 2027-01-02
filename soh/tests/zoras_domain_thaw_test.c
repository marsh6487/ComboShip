#include "global.h"
#include "mods/extended_inventory.h"
#include "soh/Enhancements/audio/SeasonWeather.h"
#include "overlays/actors/ovl_Bg_Spot07_Taki/z_bg_spot07_taki.h"
#include "scenes/overworld/spot07/spot07_scene.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(condition)                                               \
    do {                                                                 \
        if (!(condition)) {                                              \
            fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); \
            exit(1);                                                     \
        }                                                                \
    } while (0)

SaveContext gSaveContext;
PlayState* gPlayState;
int zoraWaterLook;
uintptr_t gSegments[NUM_SEGMENTS];
static int dynamicWater, dynamicIce, dynamicFalls;
static int alwaysThawed, legacyIce, registrations, deletions, alive[2], causticY;
static int previewSeason = -2, waterScrolls, frozenWaterScrolls;
static PlayState play;
static GraphicsContext gfx;
static Gfx opaque[64], translucent[4096], scroll[16];
static Vtx cascadeVertices[4096];
static size_t cascadeUsed;
static Mtx matrix;
static CollisionHeader nativeCollision;
static WaterBox waterBoxes[2];
static SaveContext saveBefore;
static NeiSaveData nei, neiBefore;
static const void* registeredHeader;
const void* sZorasDomainEntranceTextures[] = { gZorasDomainDayEntranceTex, gZorasDomainNightEntranceTex };

int32_t CVarGetInteger(const char* name, int32_t fallback) {
    if (!strcmp(name, "gEnhancements.Graphics.DynamicIce"))
        return dynamicIce;
    if (!strcmp(name, "gEnhancements.Graphics.DynamicWaterfalls"))
        return dynamicFalls;
    if (!strcmp(name, CVAR_ENHANCEMENT("FieldWater.Enabled"))) {
        return dynamicWater;
    }
    if (!strcmp(name, CVAR_ENHANCEMENT("AlwaysThawedZorasDomain"))) {
        return alwaysThawed;
    }
    if (!strcmp(name, CVAR_ENHANCEMENT("ZorasDomainIce"))) {
        return legacyIce;
    }
    if (!strcmp(name, SOH_SEASON_WEATHER_CVAR("Season"))) {
        return previewSeason;
    }
    return fallback;
}
NeiSaveData* Nei_Save(void) {
    return &nei;
}
u16 Nei_GetOwnedItem(u8 slot) {
    return ITEM_NONE;
}
u8 Seasons_RandoMode(void) {
    return NEI_SEASONS_INDIVIDUAL;
}
void Seasons_UpdateGates(void) {
}
void Actor_ProcessInitChain(Actor* actor, InitChainEntry* chain) {
    actor->scale.x = actor->scale.y = actor->scale.z = 0.1f;
}
void CollisionHeader_GetVirtual(void* resource, CollisionHeader** result) {
    registeredHeader = resource;
    *result = &nativeCollision;
}
s32 DynaPoly_SetBgActor(PlayState* current, DynaCollisionContext* dyna, Actor* actor, CollisionHeader* header) {
    REQUIRE(current == &play && dyna == &play.colCtx.dyna && header == &nativeCollision);
    REQUIRE(actor->params == 0 || actor->params == 1);
    REQUIRE(!alive[actor->params]);
    alive[actor->params] = 1;
    ++registrations;
    return actor->params;
}
void DynaPoly_DeleteBgActor(PlayState* current, DynaCollisionContext* dyna, s32 id) {
    REQUIRE(current == &play && dyna == &play.colCtx.dyna);
    if (id == BGACTOR_NEG_ONE || id == BGACTOR_INVALID) {
        return;
    }
    REQUIRE(id >= 0 && id < 2 && alive[id]);
    alive[id] = 0;
    ++deletions;
}
void FrameInterpolation_RecordOpenChild(const void* child, int line) {
}
void FrameInterpolation_RecordCloseChild(void) {
}
void Gfx_SetupDL_25Opa(GraphicsContext* current) {
    REQUIRE(current == &gfx);
}
void Gfx_SetupDL_25Xlu(GraphicsContext* current) {
    REQUIRE(current == &gfx);
}
Mtx* Matrix_NewMtx(GraphicsContext* current, char* file, s32 line) {
    REQUIRE(current == &gfx);
    return &matrix;
}
void* Graph_Alloc(GraphicsContext* current, size_t size) {
    REQUIRE(current == &gfx);
    REQUIRE(size % sizeof(Vtx) == 0 && cascadeUsed + size / sizeof(Vtx) <= ARRAY_COUNT(cascadeVertices));
    Vtx* ptr = cascadeVertices + cascadeUsed;
    cascadeUsed += size / sizeof(Vtx);
    return ptr;
}
void gSPVertex(Gfx* command, uintptr_t vertices, int n, int first) {
    REQUIRE(n > 0 && first >= 0 && first + n <= 32);
    REQUIRE(vertices >= (uintptr_t)cascadeVertices &&
            vertices + n * sizeof(Vtx) <= (uintptr_t)(cascadeVertices + cascadeUsed));
    __gSPVertex(command, vertices, n, first);
}
void gSPDisplayList(Gfx* command, Gfx* list) {
    __gSPDisplayList(command, list);
}
void Gfx_DrawDListXlu(PlayState* current, Gfx* list) {
    REQUIRE(current == &play);
    gSPDisplayList(current->state.gfxCtx->polyXlu.p++, list);
}
void gSPSegment(void* command, int segment, uintptr_t base) {
    __gSPSegment((Gfx*)command, segment, base);
}
Gfx* Gfx_TwoTexScrollEx(GraphicsContext* current, s32 tile1, u32 x1, u32 y1, s32 width1, s32 height1, s32 tile2, u32 x2,
                        u32 y2, s32 width2, s32 height2, s32 dx1, s32 dy1, s32 dx2, s32 dy2) {
    REQUIRE(current == &gfx);
    if (width1 == 64 && height1 == 32 && width2 == 64 && height2 == 32) {
        causticY = y2;
    }
    if (tile1 == 4 && tile2 == 5) {
        REQUIRE(x1 == 7 && y1 == 10 && x2 == 19 && y2 == 22);
        REQUIRE(width1 == 16 && height1 == 32 && width2 == 64 && height2 == 128);
        REQUIRE(dx1 == 1 && dy1 == -3 && dx2 == 6 && dy2 == -8);
        ++waterScrolls;
    }
    return scroll;
}
Gfx* Gfx_TwoTexScroll(GraphicsContext* current, s32 tile1, u32 x1, u32 y1, s32 width1, s32 height1, s32 tile2, u32 x2,
                      u32 y2, s32 width2, s32 height2) {
    REQUIRE(current == &gfx && (x1 | y1 | x2 | y2) == 0);
    if (tile1 == 4 && tile2 == 5) {
        REQUIRE(width1 == 16 && height1 == 32 && width2 == 64 && height2 == 128);
    }
    ++frozenWaterScrolls;
    return scroll;
}

#include "zoras_domain_actor.inc"
#include "zoras_domain_native.inc"

void SeasonScene_UpdateWater(PlayState* current);

static void Configure(int adult, int season, int thawed, int legacy) {
    memset(&gSaveContext, 0, sizeof(gSaveContext));
    memset(&nei, 0, sizeof(nei));
    gSaveContext.linkAge = adult ? LINK_AGE_ADULT : LINK_AGE_CHILD;
    Nei_Save()->season = season < 0 ? SEASON_OFF : season;
    Nei_Save()->seasonsOwned = season < 0 ? 0 : NEI_SEASONS_MASK;
    Nei_Save()->seasonsRodOwned = season >= 0;
    gSaveContext.eventChkInf[3] = 0xA55A;
    gSaveContext.infTable[7] = 0x5AA5;
    alwaysThawed = thawed;
    legacyIce = legacy;
    registrations = deletions = 0;
    REQUIRE(!alive[0] && !alive[1]);
    play.sceneNum = SCENE_ZORAS_DOMAIN;
    saveBefore = gSaveContext;
    neiBefore = nei;
}

static int HasList(Gfx* begin, Gfx* end, const void* list) {
    for (; begin < end; ++begin) {
        if ((begin->words.w0 >> 24) == G_DL && begin->words.w1 == (uintptr_t)list) {
            return 1;
        }
    }
    return 0;
}

static void CheckDraw(BgSpot07Taki* actor, int frozen) {
    gfx.polyOpa.p = opaque;
    gfx.polyXlu.p = translucent;
    BgSpot07Taki_Draw(&actor->dyna.actor, &play);
    const int type = actor->dyna.actor.params;
    const void* water = type ? object_spot07_object_DL_000BE0 : object_spot07_object_DL_000460;
    const void* ice = type ? object_spot07_object_DL_003210 : object_spot07_object_DL_001CF0;
    REQUIRE(HasList(translucent, gfx.polyXlu.p, water) == !frozen);
    int markers = 0, refractionPackets = 0;
    const int expectRefraction = dynamicWater && !frozen && !SeasonScene_IsWaterScrollFrozen(&play);
    for (Gfx* cmd = translucent; cmd < gfx.polyXlu.p; ++cmd) {
        if (cmd->words.w0 >> 24 == G_FIELD_GRASS) {
            const int field = (cmd->words.w0 >> 16) & 255;
            if (field == 40) {
                REQUIRE(markers == 1 && !refractionPackets && !(cmd->words.w0 & 65535) && !cmd->words.w1);
                ++refractionPackets;
                continue;
            }
            if (field == FIELD_SURFACE_POLICY) {
                REQUIRE(SeasonScene_DriesRoomPools(&play) && (cmd->words.w0 & FIELD_ROOM_DRY));
                continue;
            }
            REQUIRE(field == (markers ? 8 : 7));
            if (!markers) {
                REQUIRE(cmd->words.w0 & 4096);
                REQUIRE(cmd[1 + expectRefraction + SeasonScene_DriesRoomPools(&play)].words.w1 == (uintptr_t)water);
            }
            ++markers;
        }
    }
    REQUIRE(refractionPackets == expectRefraction);
    REQUIRE(markers == ((dynamicWater || SeasonScene_DriesRoomPools(&play)) && !frozen ? 2 : 0));
    REQUIRE(HasList(opaque, gfx.polyOpa.p, ice) == frozen);
    REQUIRE(alive[type] == frozen);
    REQUIRE(!memcmp(&gSaveContext, &saveBefore, sizeof(gSaveContext)));
    REQUIRE(!memcmp(&nei, &neiBefore, sizeof(nei)));
}

static void ActorMatrix(void) {
    for (int adult = 0; adult <= 1; ++adult) {
        for (int season = -1; season <= SEASON_OFF; ++season) {
            for (int thawed = 1; thawed >= 0; --thawed) {
                for (int legacy = 0; legacy <= 2; ++legacy) {
                    Configure(adult, season, thawed, legacy);
                    for (int type = 0; type < 2; ++type) {
                        BgSpot07Taki actor = { 0 };
                        actor.dyna.actor.params = type;
                        int frozen = thawed                    ? 0
                                     : season == SEASON_WINTER ? 1
                                     : season == SEASON_SUMMER ? 0
                                     : legacy == 1             ? 1
                                     : legacy == 2             ? 0
                                                               : adult;
                        BgSpot07Taki_Init(&actor.dyna.actor, &play);
                        CheckDraw(&actor, frozen);
                        if (frozen) {
                            REQUIRE(registeredHeader == (const void*)(type ? object_spot07_object_Col_0038FC
                                                                           : object_spot07_object_Col_002590));
                        }
                        int before = registrations + deletions;
                        for (int frame = 0; frame < 5; ++frame) {
                            BgSpot07Taki_Update(&actor.dyna.actor, &play);
                            CheckDraw(&actor, frozen);
                        }
                        REQUIRE(registrations + deletions == before);
                        BgSpot07Taki_Destroy(&actor.dyna.actor, &play);
                    }
                    REQUIRE(!memcmp(&gSaveContext, &saveBefore, sizeof(gSaveContext)));
                    REQUIRE(!memcmp(&nei, &neiBefore, sizeof(nei)));
                    REQUIRE(registrations == deletions);
                }
            }
        }
    }
}

static void LiveToggle(void) {
    Configure(1, SEASON_WINTER, 0, 0);
    BgSpot07Taki actors[2] = { 0 };
    for (int type = 0; type < 2; ++type) {
        actors[type].dyna.actor.params = type;
        BgSpot07Taki_Init(&actors[type].dyna.actor, &play);
    }
    for (int cycle = 0; cycle < 10; ++cycle) {
        for (int thawed = 1; thawed >= 0; --thawed) {
            alwaysThawed = thawed;
            for (int type = 0; type < 2; ++type) {
                BgSpot07Taki_Update(&actors[type].dyna.actor, &play);
                CheckDraw(&actors[type], !thawed);
            }
        }
    }
    for (int type = 0; type < 2; ++type) {
        BgSpot07Taki_Destroy(&actors[type].dyna.actor, &play);
    }
    REQUIRE(registrations == deletions);
}

static void WaterAndCaustics(void) {
    for (int thawed = 0; thawed <= 1; ++thawed) {
        for (int season = -1; season <= SEASON_OFF; ++season) {
            Configure(1, season, thawed, 0);
            waterBoxes[0].ySurface = 100;
            waterBoxes[1].ySurface = 877;
            nativeCollision.waterBoxes = waterBoxes;
            nativeCollision.numWaterBoxes = 2;
            play.colCtx.colHeader = &nativeCollision;
            SeasonScene_UpdateWater(&play);
            const int drained = !thawed && season == SEASON_SUMMER;
            REQUIRE(waterBoxes[0].ySurface == (drained ? -32000 : 100));
            REQUIRE(waterBoxes[1].ySurface == (drained ? -32000 : 877));
            REQUIRE(Seasons_WalksOnWater() == (!thawed && season == SEASON_WINTER));
            REQUIRE(zoraWaterLook == (thawed ? 0 : season == SEASON_WINTER ? 1 : season == SEASON_SUMMER ? 2 : 0));
            // Leave the Domain: normal seasonal physics and resources must resume.
            play.sceneNum = SCENE_LAKE_HYLIA;
            SeasonScene_UpdateWater(&play);
            REQUIRE(Seasons_WalksOnWater() == (season == SEASON_WINTER));
            REQUIRE(zoraWaterLook == (season == SEASON_WINTER ? 1 : season == SEASON_SUMMER ? 2 : 0));
            // Return: undo cached suppression even when it came from the same collision header.
            play.sceneNum = SCENE_ZORAS_DOMAIN;
            SeasonScene_UpdateWater(&play);
            REQUIRE(waterBoxes[0].ySurface == (drained ? -32000 : 100));
            REQUIRE(!memcmp(&gSaveContext, &saveBefore, sizeof(gSaveContext)));
            REQUIRE(!memcmp(&nei, &neiBefore, sizeof(nei)));
            Nei_Save()->season = SEASON_OFF;
            SeasonScene_UpdateWater(&play);
            REQUIRE(waterBoxes[0].ySurface == 100 && waterBoxes[1].ySurface == 877);
        }
    }
    Configure(1, -1, 0, 0);
    for (int frame = 0; frame < 300; frame += 23) {
        play.gameplayFrames = frame;
        for (int adult = 0; adult <= 1; ++adult) {
            gSaveContext.linkAge = adult ? LINK_AGE_ADULT : LINK_AGE_CHILD;
            for (int thawed = 0; thawed <= 1; ++thawed) {
                alwaysThawed = thawed;
                gfx.polyOpa.p = opaque;
                gfx.polyXlu.p = translucent;
                func_8009E730(&play);
                REQUIRE(causticY == (adult && !thawed ? 0 : 127 - frame % 128));
            }
        }
    }
}

static void WinterWaterScroll(void) {
    Configure(0, -1, 0, 0);
    waterScrolls = frozenWaterScrolls = 0;
    const s32 interior = SCENE_WATER_TEMPLE;
    for (int mode = 0; mode < 5; ++mode) {
        play.sceneNum = mode == 4 ? SCENE_ZORAS_DOMAIN : interior;
        alwaysThawed = mode == 4;
        previewSeason = mode == 1 ? SEASON_WINTER : -1;
        nei.season = mode >= 2 ? SEASON_WINTER : SEASON_OFF;
        nei.seasonsRodOwned = mode >= 2;
        nei.seasonsOwned = mode >= 2 ? NEI_SEASONS_MASK : 0;
        gSaveContext.gameMode = mode == 3 ? GAMEMODE_TITLE_SCREEN : GAMEMODE_NORMAL;
        for (int tick = 0; tick < 3; ++tick) {
            play.gameplayFrames += 47;
            REQUIRE(Gfx_TwoTexWaterScroll(&play, 4, 7, 10, 16, 32, 5, 19, 22, 64, 128, 1, -3, 6, -8) == scroll);
        }
    }
    REQUIRE(frozenWaterScrolls == 6 && waterScrolls == 9);
    previewSeason = -2;
}

static void WideWaterRestoration(void) {
    Configure(1, SEASON_SUMMER, 0, 0);
    waterBoxes[0].ySurface = 70000;
    waterBoxes[1].ySurface = -70000;
    nativeCollision.waterBoxes = waterBoxes;
    nativeCollision.numWaterBoxes = ARRAY_COUNT(waterBoxes);
    play.colCtx.colHeader = &nativeCollision;
    SeasonScene_UpdateWater(&play);
    REQUIRE(waterBoxes[0].ySurface == -32000 && waterBoxes[1].ySurface == -32000);
    Nei_Save()->season = SEASON_OFF;
    SeasonScene_UpdateWater(&play);
    REQUIRE(waterBoxes[0].ySurface == 70000 && waterBoxes[1].ySurface == -70000);
    REQUIRE(!memcmp(&gSaveContext, &saveBefore, sizeof(gSaveContext)));
    neiBefore.season = SEASON_OFF;
    REQUIRE(!memcmp(&nei, &neiBefore, sizeof(nei)));
}

static void RoomSurfaces(void) {
    REQUIRE(FieldGrass_InScene(SCENE_HYRULE_FIELD) && FieldGrass_InScene(SCENE_KOKIRI_FOREST) &&
            FieldGrass_InScene(SCENE_KAKARIKO_VILLAGE) && FieldGrass_InScene(SCENE_SACRED_FOREST_MEADOW) &&
            FieldGrass_InScene(SCENE_LOST_WOODS) && FieldGrass_InScene(SCENE_GRAVEYARD) &&
            FieldGrass_InScene(SCENE_ZORAS_RIVER) && FieldGrass_InScene(SCENE_LON_LON_RANCH) &&
            !FieldGrass_InScene(SCENE_ZORAS_DOMAIN) && !FieldGrass_InScene(SCENE_STABLE));
    Configure(0, -1, 0, 0);
    play.sceneNum = SCENE_HYRULE_FIELD;
    WaterBox boxes[] = {
        { .room = 3, .xMin = 70000, .ySurface = -115, .zMin = -73000, .xLength = 200, .zLength = 530 },
        { .room = -1, .xLength = 80, .zLength = 80, .ySurface = -32000 },
        { .room = 0, .xLength = 80, .zLength = 0 },
    };
    CollisionHeader header = { .numWaterBoxes = ARRAY_COUNT(boxes), .waterBoxes = boxes };
    play.colCtx.colHeader = &header;
    Gfx* cursor = translucent;
    REQUIRE(!SceneWater_BeginRoom(&play, &cursor, 0) && cursor == translucent);
    REQUIRE(SceneWater_BeginRoom(&play, &cursor, 3) && cursor == translucent + 4);
    REQUIRE((int32_t)translucent[1].words.w1 == -115 && (int32_t)translucent[2].words.w1 == 70000 &&
            (int32_t)translucent[3].words.w1 == -73000);
    REQUIRE((translucent[2].words.w0 & 65535) == 200 && (translucent[3].words.w0 & 65535) == 530);
    boxes[0].room = 1;
    play.sceneNum = SCENE_ZORAS_RIVER;
    cursor = translucent;
    REQUIRE(SceneWater_BeginRoom(&play, &cursor, 0) && cursor == translucent + 4);
    play.sceneNum = SCENE_BOTTOM_OF_THE_WELL;
    cursor = translucent;
    REQUIRE(!SceneWater_BeginRoom(&play, &cursor, 2) && cursor == translucent);
    REQUIRE(SceneWater_BeginRoom(&play, &cursor, 0) && cursor == translucent + 4);
    // Only saved Winter, not a weather preview, receives seasonal ice packets.
    dynamicIce = 1;
    dynamicWater = 0;
    Configure(0, SEASON_WINTER, 0, 0);
    play.sceneNum = SCENE_ZORAS_RIVER;
    play.colCtx.colHeader = &header;
    cursor = translucent;
    REQUIRE(SceneWater_Enabled(&play) && SceneWater_BeginRoom(&play, &cursor, 0));
    REQUIRE(cursor == translucent + 4 && (translucent[0].words.w0 & FIELD_SURFACE_ICE));
    Configure(0, SEASON_SPRING, 0, 0);
    play.sceneNum = SCENE_ZORAS_RIVER;
    previewSeason = SEASON_WINTER;
    REQUIRE(!SceneWater_Enabled(&play));
    previewSeason = -2;
    Configure(0, SEASON_WINTER, 1, 0);
    REQUIRE(!SceneWater_Enabled(&play));
    dynamicIce = 0;
    dynamicWater = 1;
    play.colCtx.colHeader = NULL;
    // Authored waterfalls have no waterbox; falling water is independent of
    // horizontal dynamic water. Summer drying is independent of ALL shaders.
    dynamicWater = 0;
    dynamicIce = 0;
    dynamicFalls = 1;
    Configure(0, SEASON_SPRING, 0, 0);
    const int scenes[] = { SCENE_LAKE_HYLIA, SCENE_KOKIRI_FOREST, SCENE_GERUDO_VALLEY, SCENE_ZORAS_DOMAIN };
    for (unsigned i = 0; i < ARRAY_COUNT(scenes); ++i) {
        play.sceneNum = scenes[i];
        cursor = translucent;
        REQUIRE(SceneWater_BeginRoom(&play, &cursor, 0) && cursor == translucent + 2);
        REQUIRE((translucent[1].words.w0 & 65535) == FIELD_ROOM_FALL);
    }
    // Liquid Domain room water also receives the refraction selector.
    dynamicWater = 1;
    play.sceneNum = SCENE_ZORAS_DOMAIN;
    cursor = translucent;
    REQUIRE(SceneWater_BeginRoom(&play, &cursor, 0) && cursor == translucent + 3);
    REQUIRE(((translucent[1].words.w0 >> 16) & 255) == 40 && !(translucent[1].words.w0 & 65535) &&
            !translucent[1].words.w1);
    REQUIRE((translucent[2].words.w0 & 65535) == (FIELD_ROOM_FALL | FIELD_ROOM_WATER));
    dynamicWater = 0;
    // The author's impact subtree is nested in the native high-water
    // display list. Route its exact texture identities when only falls are on.
    play.sceneNum = SCENE_LAKE_HYLIA;
    gfx.polyXlu.p = translucent;
    SceneWater_DrawSurface(&play, scroll, false);
    REQUIRE(gfx.polyXlu.p == translucent + 4 && HasList(translucent, gfx.polyXlu.p, scroll));
    REQUIRE((translucent[0].words.w0 & FIELD_SURFACE_ACTOR) && !(translucent[0].words.w0 & FIELD_SURFACE_FALL) &&
            (translucent[1].words.w0 & 65535) == FIELD_ROOM_FALL);
    dynamicWater = 1;
    gfx.polyXlu.p = translucent;
    SceneWater_DrawSurface(&play, scroll, false);
    REQUIRE(gfx.polyXlu.p == translucent + 4 &&
            (translucent[1].words.w0 & 65535) == (FIELD_ROOM_FALL | FIELD_ROOM_WATER));
    dynamicWater = 0;
    dynamicFalls = 0;
    gfx.polyXlu.p = translucent;
    SceneWater_DrawSurface(&play, scroll, false);
    REQUIRE(gfx.polyXlu.p == translucent + 4 && HasList(translucent, gfx.polyXlu.p, scroll));
    REQUIRE((translucent[1].words.w0 & 65535) == FIELD_HIDE_LAKE_FALLS);
    REQUIRE(((translucent[3].words.w0 >> 16) & 255) == 8);
    // Disabling custom falls never disables the ordinary lake surface.
    dynamicWater = 1;
    gfx.polyXlu.p = translucent;
    SceneWater_DrawSurface(&play, scroll, false);
    REQUIRE(gfx.polyXlu.p == translucent + 4 && HasList(translucent, gfx.polyXlu.p, scroll));
    REQUIRE((translucent[1].words.w0 & 65535) == (FIELD_HIDE_LAKE_FALLS | FIELD_ROOM_WATER));
    dynamicWater = 0;
    dynamicFalls = 1;
    dynamicIce = 1;
    Configure(0, SEASON_WINTER, 0, 0);
    play.sceneNum = SCENE_LAKE_HYLIA;
    gfx.polyXlu.p = translucent;
    SceneWater_DrawSurface(&play, scroll, false);
    REQUIRE(gfx.polyXlu.p == translucent + 4 && (translucent[0].words.w0 & FIELD_SURFACE_ICE) &&
            (translucent[1].words.w0 & 65535) == FIELD_ROOM_WATER);
    dynamicIce = 0;
    dynamicFalls = 0;
    Configure(0, SEASON_SUMMER, 0, 0);
    for (unsigned i = 0; i < ARRAY_COUNT(scenes); ++i) {
        play.sceneNum = scenes[i];
        cursor = translucent;
        REQUIRE(SceneWater_BeginRoom(&play, &cursor, 0) && cursor == translucent + 2);
        const u32 expected = FIELD_ROOM_DRY | (scenes[i] == SCENE_LAKE_HYLIA ? FIELD_HIDE_LAKE_FALLS : 0);
        REQUIRE((translucent[1].words.w0 & 65535) == expected);
    }
    play.sceneNum = SCENE_GROTTOS;
    cursor = translucent;
    REQUIRE(!SceneWater_BeginRoom(&play, &cursor, 0) && cursor == translucent);
    Configure(0, SEASON_SUMMER, 1, 0);
    REQUIRE(!SceneWater_BeginRoom(&play, &cursor, 0));
    dynamicWater = 1;
    puts("PASS authored room policies without water boxes; dry pools independent of shader toggles");
}

static void GrottoActorNoop(Actor* actor, PlayState* current) {
    (void)actor;
    (void)current;
}

static void GrottoMouthChecks(void) {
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
    mouths[7].world.pos.x = -32768.f;
    mouths[8].room = 3;
    mouths[9].id = ACTOR_EN_HOLL;
    mouths[10].draw = NULL;
    play.roomCtx.curRoom.num = 0;
    play.roomCtx.prevRoom.num = -1;
    ActorListEntry* list = &play.actorCtx.actorLists[ACTORCAT_ITEMACTION];
    list->head = mouths;
    list->length = 11;
    Gfx* cursor = opaque;
    FieldGrass_GrottoMouths(&play, &cursor);
    REQUIRE(cursor == opaque + 2);
    for (int i = 0; i < 2; ++i) {
        REQUIRE(((opaque[i].words.w0 >> 16) & 255) == 21);
        REQUIRE((s16)(opaque[i].words.w0 & 65535) == -125 && opaque[i].words.w1 == 0xfff1005fu);
    }
    list->length = 40;
    for (int i = 0; i < 40; ++i) {
        mouths[i].id = ACTOR_DOOR_ANA;
        mouths[i].params = 0;
        mouths[i].scale.x = .01f;
        mouths[i].room = 0;
        mouths[i].world.pos.x = -125.f;
        mouths[i].update = mouths[i].draw = GrottoActorNoop;
    }
    cursor = opaque;
    FieldGrass_GrottoMouths(&play, &cursor);
    REQUIRE(cursor == opaque + 32);
    list->head = NULL;
    list->length = 0;
    puts("PASS OoT native grotto mouth selection and bounded packet");
}

static void RevisedCascadeDraw(void) {
    dynamicWater = dynamicIce = 0;
    dynamicFalls = 1;
    Configure(0, SEASON_SPRING, 0, 0);
    for (int enabled = 0; enabled <= 1; ++enabled) {
        dynamicWater = enabled;
        for (int type = 0; type < 2; ++type) {
            BgSpot07Taki actor = { 0 };
            actor.dyna.actor.params = type;
            BgSpot07Taki_Init(&actor.dyna.actor, &play);
            cascadeUsed = 0;
            gfx.polyOpa.p = opaque;
            gfx.polyXlu.p = translucent;
            BgSpot07Taki_Draw(&actor.dyna.actor, &play);
            REQUIRE(!alive[type] && cascadeUsed > 0 && cascadeUsed < ARRAY_COUNT(cascadeVertices));
            REQUIRE(HasList(translucent, gfx.polyXlu.p,
                            type ? object_spot07_object_DL_000BE0 : object_spot07_object_DL_000460));
            int active = 0, begins = 0, pools = 0, coves = 0, curtains = 0;
            int sheetTriangles = 0, impactTriangles = 0, nativePools = 0;
            const void* pool = type ? object_spot07_object_DL_000BE0 : object_spot07_object_DL_000460;
            for (Gfx* cmd = translucent; cmd < gfx.polyXlu.p; ++cmd) {
                const unsigned op = (cmd->words.w0 >> 24) & 255;
                if (op == G_FIELD_GRASS) {
                    const int field = (cmd->words.w0 >> 16) & 255;
                    if (field == 7) {
                        REQUIRE(!active && begins < 2 && (cmd->words.w0 & FIELD_SURFACE_ACTOR));
                        REQUIRE(!!(cmd->words.w0 & FIELD_SURFACE_FALL) == (begins == 1));
                        REQUIRE(!!(cmd->words.w0 & FIELD_SURFACE_ONLY) == (begins == 1));
                        active = 1;
                        ++begins;
                    } else if (field == FIELD_SURFACE_POLICY) {
                        REQUIRE(active);
                        const u32 policy = cmd->words.w0 & 65535;
                        if (begins == 1) {
                            REQUIRE(policy ==
                                    (FIELD_DOMAIN_POOL_ONLY | FIELD_ROOM_FALL | (dynamicWater ? FIELD_ROOM_WATER : 0)));
                            ++pools;
                        } else {
                            REQUIRE(begins == 2 && policy == FIELD_DOMAIN_CURTAIN && nativePools == 1);
                            ++curtains;
                        }
                    } else if (field == 40) {
                        REQUIRE(active && begins == 1 && !(cmd->words.w0 & 65535) && !cmd->words.w1);
                        ++coves;
                    } else if (field == 8) {
                        REQUIRE(active);
                        active = 0;
                    }
                } else if (op == G_DL && cmd->words.w1 == (uintptr_t)pool) {
                    REQUIRE(active && begins == 1 && pools == 1);
                    ++nativePools;
                } else if (op == G_TRI2) {
                    // The sheet uses the curtain material; the textured splash
                    // deliberately stays outside every framebuffer water scope.
                    REQUIRE(begins == 2 && curtains == 1);
                    if (active) {
                        REQUIRE(impactTriangles == 0);
                        ++sheetTriangles;
                    } else {
                        REQUIRE(sheetTriangles == (ZORA_CASCADE_ROWS - 1) * ZORA_CASCADE_LANES);
                        ++impactTriangles;
                    }
                }
            }
            REQUIRE(!active && begins == 2 && pools == 1 && nativePools == 1 && curtains == 1 && coves == dynamicWater);
            REQUIRE(sheetTriangles == (ZORA_CASCADE_ROWS - 1) * ZORA_CASCADE_LANES);
            REQUIRE(impactTriangles == (ZORA_IMPACT_BED_ROWS - 1) * (ZORA_IMPACT_BED_COLUMNS - 1) +
                                           ZORA_IMPACT_SHEETS * (ZORA_IMPACT_ROWS - 1) * (ZORA_IMPACT_LANES - 1) +
                                           4 * ZORA_IMPACT_DROPS);
            BgSpot07Taki_Destroy(&actor.dyna.actor, &play);
        }
    }
    dynamicWater = dynamicFalls = 0;
    puts("PASS native Domain checkbox revised sheet and independent contact impact");
}

int main(void) {
    gPlayState = &play;
    play.state.gfxCtx = &gfx;
    play.colCtx.dyna.bgActorMax = ARRAY_COUNT(alive);
    ActorMatrix();
    RevisedCascadeDraw();
    dynamicWater = 1;
    ActorMatrix();
    LiveToggle();
    RoomSurfaces();
    GrottoMouthChecks();
    dynamicWater = 0;
    WaterAndCaustics();
    WinterWaterScroll();
    WideWaterRestoration();
    puts("PASS age/season/legacy matrix, native water display lists, collision toggles, save immutability, caustics");
    return 0;
}
