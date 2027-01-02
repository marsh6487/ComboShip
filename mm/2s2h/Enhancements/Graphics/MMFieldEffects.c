#include "MMFieldEffects.h"
#include "global.h"
#include "render/FieldSurfaceHost.h"
#include "mods/extended_inventory.h"
#include "2s2h/Enhancements/Audio/MMWeather.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <string.h>

typedef struct {
    const PlayState* owner;
    int scene;
    u32 lastFrame, ticks60;
    int frameValid;
} FieldClock;
static FieldClock sClock;

int MMFieldEffects_IsClockTown(int scene) {
    switch (scene) {
        case SCENE_TOWN:
        case SCENE_ICHIBA:
        case SCENE_BACKTOWN:
        case SCENE_CLOCKTOWER:
        case SCENE_ALLEY:
            return true;
        default:
            return false;
    }
}

int MMFieldEffects_IsOutdoorScene(int scene) {
    switch (scene) {
        case SCENE_00KEIKOKU:
        case SCENE_F01:
        case SCENE_ROMANYMAE:
        case SCENE_20SICHITAI:
        case SCENE_20SICHITAI2:
        case SCENE_24KEMONOMITI:
        case SCENE_26SARUNOMORI:
        case SCENE_22DEKUCITY:
        case SCENE_10YUKIYAMANOMURA:
        case SCENE_10YUKIYAMANOMURA2:
        case SCENE_17SETUGEN:
        case SCENE_17SETUGEN2:
        case SCENE_11GORONNOSATO:
        case SCENE_11GORONNOSATO2:
        case SCENE_30GYOSON:
        case SCENE_31MISAKI:
        case SCENE_35TAKI:
        case SCENE_IKANA:
        case SCENE_IKANAMAE:
        case SCENE_BOTI:
            return true;
        default:
            return MMFieldEffects_IsClockTown(scene);
    }
}

static int Paused(const PlayState* play) {
    return IS_PAUSED(&play->pauseCtx) || IREG(72) != 0;
}

void MMFieldEffects_Reset(void) {
    memset(&sClock, 0, sizeof(sClock));
}

void MMFieldEffects_Update(PlayState* play) {
    if (!play || gSaveContext.gameMode != GAMEMODE_NORMAL) {
        MMFieldEffects_Reset();
        return;
    }
    if (sClock.owner != play || sClock.scene != play->sceneId ||
        (sClock.frameValid && play->gameplayFrames < sClock.lastFrame)) {
        MMFieldEffects_Reset();
        sClock.owner = play;
        sClock.scene = play->sceneId;
    }
    if (Paused(play) || (sClock.frameValid && play->gameplayFrames == sClock.lastFrame)) {
        return;
    }
    sClock.frameValid = true;
    sClock.lastFrame = play->gameplayFrames;
    sClock.ticks60 += CLAMP(R_UPDATE_RATE, 1, 3);
}

static u32 Tick(const PlayState* play) {
    return sClock.owner == play && sClock.scene == play->sceneId ? sClock.ticks60 / 3 : 0;
}

static int Brightness(const PlayState* play) {
    const CurrentEnvLightSettings* light = &play->envCtx.lightSettings;
    return light->ambientColor[1] + light->light1Color[1];
}

static s16 Coord(float x) {
    return (x >= -32767.0f && x <= 32767.0f) ? (s16)x : 0;
}

static void Point(Gfx* command, u8 slot, Vec3f p) {
    gSPFieldGrass(command, slot, (u16)Coord(p.x), ((u32)(u16)Coord(p.y) << 16) | (u16)Coord(p.z));
}

static void GrottoMouths(const PlayState* play, Gfx** cursor) {
    const ActorListEntry* list = &play->actorCtx.actorLists[ACTORCAT_ITEMACTION];
    const Actor* actor = list->first;
    int emitted = 0;
    for (int i = 0; actor && i < list->length && emitted < 32; ++i, actor = actor->next) {
        // MM additionally has visible Door_Ana scene exits (type 0x300).
        const int type = actor->params & 0x300;
        if (actor->id != ACTOR_DOOR_ANA || !actor->update || !actor->draw || type == 0x100 || type == 0x200 ||
            !(actor->scale.x > 0.f) ||
            (actor->room >= 0 && actor->room != play->roomCtx.curRoom.num &&
             actor->room != play->roomCtx.prevRoom.num)) {
            continue;
        }
        const Vec3f p = actor->world.pos;
        if (!(p.x >= -32767.f && p.x <= 32767.f && p.y >= -32767.f && p.y <= 32767.f && p.z >= -32767.f &&
              p.z <= 32767.f)) {
            continue;
        }
        Point((*cursor)++, 21, p);
        ++emitted;
    }
}

int MMFieldGrass_Begin(PlayState* play, Gfx** cursor) {
    if (!play || !cursor || !*cursor || !CVarGetInteger(MM_FIELD_GRASS_CVAR("Enabled"), 0) ||
        !MMFieldEffects_IsOutdoorScene(play->sceneId) || gSaveContext.gameMode != GAMEMODE_NORMAL ||
        play->gameOverCtx.state != GAMEOVER_INACTIVE || play->roomCtx.curRoom.num < 0 ||
        (play->skyboxId != SKYBOX_NORMAL_SKY && play->skyboxId != SKYBOX_3) || play->envCtx.skyboxDisabled ||
        play->activeCamId < 0 || play->activeCamId >= NUM_CAMS || !GET_ACTIVE_CAM(play) ||
        (GET_ACTIVE_CAM(play)->stateFlags & CAM_STATE_UNDERWATER) || !GET_PLAYER(play)) {
        return false;
    }
    const Player* player = GET_PLAYER(play);
    const int density = CVarGetInteger(MM_FIELD_GRASS_CVAR("Density"), 2);
    const int distance = CVarGetInteger(MM_FIELD_GRASS_CVAR("Distance"), 14);
    const int distant = play->sceneId == SCENE_00KEIKOKU ? CVarGetInteger(MM_FIELD_GRASS_CVAR("Distant"), 1) : 0;
    const int season = MMWeather_SeasonForPlay(play);
    const int variant = season == SEASON_SPRING ? 3 : season == SEASON_AUTUMN ? 1 : season == SEASON_WINTER ? 2 : 0;
    const u32 flags = (density >= 1 && density <= 3 ? density : 2) |
                      ((distance >= 6 && distance <= 20 ? distance : 14) << 2) | (variant << 7) | (Paused(play) << 9) |
                      (((u32)play->sceneId & 63) << 10);
    // Full scene identity prevents collisions between the MM districts, which
    // exceed the six-bit legacy scene field, and between the two game hosts.
    gSPFieldGrass((*cursor)++, 20, 1, (u32)play->sceneId);
    gSPFieldGrass((*cursor)++, 0, flags, Tick(play));
    Point((*cursor)++, 1, GET_ACTIVE_CAM(play)->eye);
    Point((*cursor)++, 2, player->actor.world.pos);
    Point((*cursor)++, 3, player->bodyPartsPos[PLAYER_BODYPART_LEFT_FOOT]);
    Point((*cursor)++, 4, player->bodyPartsPos[PLAYER_BODYPART_RIGHT_FOOT]);
    u32 brightness = Brightness(play);
    if ((play->sceneId == SCENE_24KEMONOMITI || play->sceneId == SCENE_26SARUNOMORI) &&
        CVarGetInteger(MM_FIELD_GRASS_CVAR("LivingForest"), 0)) {
        brightness |= FIELD_GRASS_LIVING_FOREST;
    }
    gSPFieldGrass((*cursor)++, 5, brightness, distant >= 0 && distant <= 2 ? distant : 1);
    // The same room can change independently of its scene ID during a cycle.
    // Sample flags once on the game thread. Interpolated replays consume this copy.
    const u16 rooms = (u8)play->roomCtx.curRoom.num | ((u16)(u8)play->roomCtx.prevRoom.num << 8);
    const u32 environment = (u8)gSaveContext.sceneLayer | ((u32)(u8)gSaveContext.save.day << 8) |
                            (gSaveContext.save.isNight ? 1u << 16 : 0) |
                            (play->envCtx.precipitation[PRECIP_RAIN_CUR] ? 1u << 17 : 0) |
                            (play->envCtx.precipitation[PRECIP_SNOW_CUR] ? 1u << 18 : 0) |
                            (CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_WOODFALL_TEMPLE) ? 1u << 19 : 0) |
                            (CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_SNOWHEAD_TEMPLE) ? 1u << 20 : 0) |
                            (CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_GREAT_BAY_TEMPLE) ? 1u << 21 : 0) |
                            (CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_STONE_TOWER_TEMPLE) ? 1u << 22 : 0);
    gSPFieldGrass((*cursor)++, FIELD_GRASS_CONTEXT, rooms, environment);
    GrottoMouths(play, cursor);
    return true;
}

void MMFieldGrass_End(Gfx** cursor) {
    gSPFieldGrass((*cursor)++, 6, 0, 0);
}

// Saved gameplay season, not the cosmetic preview or shader checkbox.
// Preserve Woodfall’s scripted purification; the swamp boat keeps its native route over a dry bed.
int MMFieldWater_IsSummerDry(const PlayState* play) {
    if (!play || gSaveContext.gameMode != GAMEMODE_NORMAL || !Seasons_SeasonCount() ||
        Seasons_GetSeason() != SEASON_SUMMER)
        return false;
    switch (play->sceneId) {
        case SCENE_20SICHITAI:
        case SCENE_20SICHITAI2:
        case SCENE_24KEMONOMITI:
            return true;
        case SCENE_21MITURINMAE:
            return gSaveContext.sceneLayer == 0 && play->csCtx.state == CS_STATE_IDLE;
        default:
            return false;
    }
}

static int IceEnabled(const PlayState* play) {
    // The toxic swamp and actor-owned Woodfall pools retain their native
    // liquid/damage behavior even in winter.
    return play->sceneId != SCENE_20SICHITAI && play->sceneId != SCENE_21MITURINMAE &&
           CVarGetInteger(FIELD_SURFACE_ICE_CVAR, 0) && MMWeather_IsWinterWater(play) && Seasons_SeasonCount() &&
           Seasons_GetSeason() == SEASON_WINTER;
}

static int WaterEnabled(const PlayState* play, Gfx** cursor) {
    if (!play || !cursor || !*cursor || gSaveContext.gameMode != GAMEMODE_NORMAL)
        return false;
    // Keep the native winter exception in poisoned Southern Swamp. The damage
    // floor must never look like a safe sheet of seasonal ice.
    if (play->sceneId == SCENE_20SICHITAI || play->sceneId == SCENE_21MITURINMAE)
        return CVarGetInteger(MM_FIELD_WATER_CVAR("Enabled"), 0);
    return IceEnabled(play) || (CVarGetInteger(MM_FIELD_WATER_CVAR("Enabled"), 0) && !MMWeather_IsWinterWater(play));
}

static void BeginWater(const PlayState* play, Gfx* command, int actor) {
    u32 flags = Brightness(play);
    if (CVarGetInteger(MM_FIELD_WATER_CVAR("Reflections"), 1))
        flags |= 512;
    if (Paused(play))
        flags |= 1024;
    if (CVarGetInteger(MM_FIELD_WATER_CVAR("Light"), 0))
        flags |= 2048;
    if (IceEnabled(play))
        flags |= FIELD_SURFACE_ICE;
    gSPFieldGrass(command, 7, flags | (actor ? FIELD_SURFACE_ACTOR : 0), Tick(play));
}

int MMFieldWater_BeginActor(PlayState* play, Gfx** cursor) {
    if (!WaterEnabled(play, cursor) || play->sceneId == SCENE_20SICHITAI)
        return false;
    BeginWater(play, (*cursor)++, true);
    if (play->sceneId == SCENE_31MISAKI || play->sceneId == SCENE_33ZORACITY) {
        gSPFieldGrass((*cursor)++, 40, 0, 0);
    }
    return true;
}

int MMFieldWater_BeginRoom(PlayState* play, Gfx** cursor, int room) {
    // Use the loaded scene. The original-scene alias merges the two swamp states.
    const int dry = MMFieldWater_IsSummerDry(play);
    if ((!WaterEnabled(play, cursor) && !dry) || !cursor || !*cursor || room < 0 || room >= WATERBOX_ROOM_ALL) {
        return false;
    }
    const CollisionHeader* header = play->colCtx.colHeader;
    if (!header || !header->waterBoxes) {
        return false;
    }
    const int swamp =
        play->sceneId == SCENE_20SICHITAI || play->sceneId == SCENE_20SICHITAI2 || play->sceneId == SCENE_24KEMONOMITI;
    // Woodfall is drawn by DmChar01, not its static room mesh.
    if (play->sceneId == SCENE_21MITURINMAE)
        return false;
    const int ice = IceEnabled(play);
    int count = 0;
    for (int i = 0; i < header->numWaterBoxes && (ice || count < 32); ++i) {
        const WaterBox* box = &header->waterBoxes[i];
        const int boxRoom = WATERBOX_ROOM(box->properties);
        if ((boxRoom != room && boxRoom != WATERBOX_ROOM_ALL) || (box->properties & WATERBOX_FLAG_19) ||
            box->minPos.y <= BGCHECK_Y_MIN || box->xLength <= 0 || box->zLength <= 0) {
            continue;
        }
        // Only the purple room-1 damage floor uses the poison optical tint.
        // The other two overlapping boxes belong to ordinary water in their
        // own rooms; all three must participate in the dynamic liquid pass.
        const int poison = play->sceneId == SCENE_20SICHITAI && boxRoom == 1 && ((box->properties >> 8) & 0x1F) == 4;
        if (count++ == 0) {
            BeginWater(play, (*cursor)++, false);
            if (swamp) {
                gSPFieldGrass((*cursor)++, FIELD_SURFACE_POLICY, FIELD_ROOM_SWAMP | (dry ? FIELD_ROOM_DRY : 0), 0);
            }
            if (play->sceneId == SCENE_31MISAKI || play->sceneId == SCENE_33ZORACITY) {
                gSPFieldGrass((*cursor)++, 40, 0, 0);
            }
        }
        gSPFieldGrass((*cursor)++, 10, poison ? FIELD_WATER_POISON : 0, (s32)box->minPos.y);
        gSPFieldGrass((*cursor)++, 11, box->xLength, (s32)box->minPos.x);
        gSPFieldGrass((*cursor)++, 12, box->zLength, (s32)box->minPos.z);
    }
    return count != 0;
}

// Woodfall's pool is an actor display list in both the opaque poison
// and translucent purified states. The draw owner supplies the actual state.
int MMFieldWater_BeginWoodfall(PlayState* play, Gfx** cursor, int poison, int opaque) {
    if (!WaterEnabled(play, cursor) || play->sceneId != SCENE_21MITURINMAE || play->csCtx.state != CS_STATE_IDLE ||
        play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF)
        return false;
    BeginWater(play, (*cursor)++, true);
    gSPFieldGrass((*cursor)++, FIELD_WATER_ACTOR_STYLE,
                  (poison ? FIELD_WATER_POISON : 0) | (opaque ? FIELD_WATER_NATIVE_DEPTH : 0), 0);
    return true;
}

int MMFieldSurface_BeginActor(PlayState* play, Gfx** cursor, unsigned mode) {
    if (!play || gSaveContext.gameMode != GAMEMODE_NORMAL)
        return false;
    return FieldSurface_BeginActor(cursor, mode, Brightness(play), Tick(play), Paused(play));
}

void MMFieldWater_End(Gfx** cursor) {
    gSPFieldGrass((*cursor)++, 8, 0, 0);
}
