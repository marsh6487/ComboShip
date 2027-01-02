#include "MMWetSurface.h"
#include "fast/FieldSurfaceMaterial.h"
#include "global.h"
#include "MMFieldEffects.h"
#include "../../../../combo/render/FieldEnvironmentHost.h"
#include "../../../../combo/render/FieldFogHost.h"
#include "../../../../combo/render/FieldWetContactHost.h"
#include "mods/extended_inventory.h"
#include "2s2h/Enhancements/Audio/MMWeather.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <math.h>
#include <string.h>

typedef struct {
    const PlayState* owner;
    int scene, room;
    u32 lastFrame, ticks60;
    int frameValid;
    float wetness;
    u8 rain;
} WetState;
extern u16 MmStormLight(const PlayState* play);
static WetState sState;
static FieldWetContactState sWetContact;
static FieldFogHostState sFieldFog;

static int NaturallyDamp(int scene) {
    return scene == SCENE_33ZORACITY || scene == SCENE_31MISAKI || scene == SCENE_35TAKI;
}

static int EligibleForContext(const PlayState* play, int damp) {
    if (!play || gSaveContext.gameMode != GAMEMODE_NORMAL || play->gameOverCtx.state != GAMEOVER_INACTIVE ||
        play->roomCtx.curRoom.num < 0 || play->transitionTrigger != TRANS_TRIGGER_OFF ||
        play->transitionMode != TRANS_MODE_OFF || play->soaringCsOrSoTCsPlaying || play->csCtx.state != CS_STATE_IDLE ||
        play->activeCamId < 0 || play->activeCamId >= NUM_CAMS || !GET_ACTIVE_CAM(play) ||
        (GET_ACTIVE_CAM(play)->stateFlags & CAM_STATE_UNDERWATER)) {
        return false;
    }
    // Native exposure includes special outdoor skies such as the playable opening forest.
    return (damp && NaturallyDamp(play->sceneId)) ||
           (play->sceneId != SCENE_INSIDETOWER && MMWeather_IsRainExposed(play));
}

static int Eligible(const PlayState* play) {
    return CVarGetInteger(MM_WET_SURFACE_CVAR, 0) && EligibleForContext(play, 1);
}

static int BuildingEligible(const PlayState* play) {
    // Architecture follows rain exposure, not the ground grass/field list.
    return CVarGetInteger(FIELD_WET_BUILDINGS_CVAR, 0) && play && play->activeCamId >= 0 &&
           play->activeCamId < NUM_CAMS && play->sceneId != SCENE_INSIDETOWER && MMWeather_IsRainExposed(play) &&
           play->roomCtx.curRoom.num >= 0 && play->transitionTrigger == TRANS_TRIGGER_OFF &&
           play->transitionMode == TRANS_MODE_OFF && !play->soaringCsOrSoTCsPlaying &&
           play->csCtx.state == CS_STATE_IDLE;
}

static unsigned FogEligible(const PlayState* play) {
    const bool mist = CVarGetInteger(MM_DYNAMIC_FOG_CVAR, 0) &&
                      FieldFogHost_Density(CVarGetInteger(MM_DYNAMIC_FOG_DENSITY_CVAR, 85)) != 0;
    const bool environment = FieldEnvironmentHost_Enabled();
    if ((!mist && !environment) || !play || !GET_PLAYER(play))
        return 0;
    const bool exposed = mist && EligibleForContext(play, 0);
    // Enclosed rooms still receive their own lamps, actors and contact shading.
    const bool actors = environment && gSaveContext.gameMode == GAMEMODE_NORMAL &&
                        play->gameOverCtx.state == GAMEOVER_INACTIVE && play->roomCtx.curRoom.num >= 0 &&
                        play->transitionTrigger == TRANS_TRIGGER_OFF && play->transitionMode == TRANS_MODE_OFF &&
                        !play->soaringCsOrSoTCsPlaying && play->csCtx.state == CS_STATE_IDLE &&
                        play->activeCamId >= 0 && play->activeCamId < NUM_CAMS && GET_ACTIVE_CAM(play) &&
                        !(GET_ACTIVE_CAM(play)->stateFlags & CAM_STATE_UNDERWATER);
    return (exposed ? FIELD_CAPTURE_MIST : 0) | (actors ? FIELD_CAPTURE_ENVIRONMENT | FIELD_CAPTURE_ACTORS : 0);
}

// Mirror the native rain presentation order, not just its underlying maximum:
// spring/autumn/global rain override, season suppression, then storm/SOS.
// Native snow is excluded, except for an intentionally visible global override.
static u8 Rain(PlayState* play) {
    int density = MMWeather_RainDensity();
    if (density <= 0) {
        if (MMWeather_SeasonClearsRain() || play->envCtx.precipitation[PRECIP_SNOW_CUR] != 0 ||
            (play->envCtx.precipitation[PRECIP_SOS_MAX] == 0 && Environment_GetStormState(play) == STORM_STATE_OFF)) {
            return 0;
        }
        density = play->envCtx.precipitation[PRECIP_RAIN_CUR];
    }
    return CLAMP(density, 0, 60) * 255 / 60;
}

typedef struct {
    const LightPoint* point;
    float distanceSquared;
    int glow;
} ChosenLight;

#define MM_WET_SURFACE_LIGHTS 4

static int Closer(ChosenLight a, ChosenLight b) {
    // Prefer emissive halo sources (including Tatl's real moving light) to
    // supplemental actor illumination, then choose the nearest within that class.
    return !b.point || (a.glow != b.glow ? a.glow : a.distanceSquared < b.distanceSquared);
}

static void NearbyLights(const PlayState* play, ChosenLight chosen[MM_WET_SURFACE_LIGHTS]) {
    Vec3f eye = GET_ACTIVE_CAM(play)->eye;
    const LightNode* node = play->lightCtx.listHead;
    int i, index;
    memset(chosen, 0, sizeof(ChosenLight) * MM_WET_SURFACE_LIGHTS);
    // Native light list has a fixed 32-node pool. Bound the traversal regardless.
    for (index = 0; node && index < LIGHTS_BUFFER_SIZE; ++index, node = node->next) {
        if (!node->info || (node->info->type != LIGHT_POINT_GLOW && node->info->type != LIGHT_POINT_NOGLOW)) {
            continue;
        }
        const LightPoint* light = &node->info->params.point;
        if (light->radius <= 0 || !(light->color[0] || light->color[1] || light->color[2])) {
            continue;
        }
        const float dx = light->x - eye.x;
        const float dy = light->y - eye.y;
        const float dz = light->z - eye.z;
        const float distanceSquared = dx * dx + dy * dy + dz * dz;
        const float reach = 800.0f + CLAMP(light->radius, 0, 1200);
        if (!isfinite(distanceSquared) || distanceSquared > reach * reach) {
            continue;
        }
        ChosenLight candidate = { light, distanceSquared, node->info->type == LIGHT_POINT_GLOW };
        // Identical coordinates may have both native glow and diffuse lights.
        // Use only one of these to avoid doubling reflected brightness.
        for (i = 0; i < MM_WET_SURFACE_LIGHTS; ++i) {
            const LightPoint* other = chosen[i].point;
            if (other && light->x == other->x && light->y == other->y && light->z == other->z) {
                if (Closer(candidate, chosen[i])) {
                    // Remove the duplicate and reinsert by the same stable rank.
                    int j;
                    for (j = i; j + 1 < MM_WET_SURFACE_LIGHTS; ++j) {
                        chosen[j] = chosen[j + 1];
                    }
                    chosen[MM_WET_SURFACE_LIGHTS - 1] = (ChosenLight){ 0 };
                } else {
                    candidate.point = NULL;
                }
                break;
            }
        }
        if (!candidate.point) {
            continue;
        }
        for (i = 0; i < MM_WET_SURFACE_LIGHTS; ++i) {
            if (Closer(candidate, chosen[i])) {
                ChosenLight displaced = chosen[i];
                chosen[i] = candidate;
                candidate = displaced;
                if (!candidate.point) {
                    break;
                }
            }
        }
    }
}

static u32 PackPair(s16 upper, s16 lower) {
    return ((u32)(u16)upper << 16) | (u16)lower;
}

static int ValidHeight(float y) {
    return isfinite(y) && y > BGCHECK_Y_MIN && y <= 32767.0f;
}

static int FloorHeight(const PlayState* play, s32* floor) {
    const Actor* player = play->actorCtx.actorLists[ACTORCAT_PLAYER].first;
    if (!player) {
        return false;
    }
    float height = player->floorHeight;
    if (!ValidHeight(height)) {
        height = player->world.pos.y;
    }
    if (!ValidHeight(height)) {
        return false;
    }
    *floor = (s32)lroundf(height);
    return true;
}

void MMWetSurface_Reset(void) {
    memset(&sState, 0, sizeof(sState));
    FieldFogHost_Reset(&sFieldFog);
    FieldWetContact_Reset(&sWetContact);
}

void MMWetSurface_Update(PlayState* play) {
    if (FogEligible(play)) {
        const Player* player = GET_PLAYER(play);
        FieldFogHost_Update(&sFieldFog, play, play->sceneId, play->roomCtx.curRoom.num, play->gameplayFrames,
                            CLAMP(R_UPDATE_RATE, 1, 3), IS_PAUSED(&play->pauseCtx) || IREG(72) != 0,
                            player->meleeWeaponState > 0,
                            (player->stateFlags1 & PLAYER_STATE1_CHARGING_SPIN_ATTACK) != 0);
    } else {
        FieldFogHost_Reset(&sFieldFog);
    }
    if (!Eligible(play) && !BuildingEligible(play)) {
        FieldWetContact_Reset(&sWetContact);
        memset(&sState, 0, sizeof(sState));
        return;
    }
    if (sState.owner != play || sState.scene != play->sceneId || sState.room != play->roomCtx.curRoom.num ||
        (sState.frameValid && play->gameplayFrames < sState.lastFrame)) {
        FieldWetContact_Reset(&sWetContact);
        memset(&sState, 0, sizeof(sState));
        sState.owner = play;
        sState.scene = play->sceneId;
        sState.room = play->roomCtx.curRoom.num;
    }
    if (Eligible(play))
        FieldWetContact_Scope(&sWetContact, play, play->sceneId, play->roomCtx.curRoom.num);
    else
        FieldWetContact_Reset(&sWetContact);
    if (IS_PAUSED(&play->pauseCtx) || IREG(72) != 0 ||
        (sState.frameValid && play->gameplayFrames == sState.lastFrame)) {
        return;
    }
    sState.frameValid = true;
    sState.lastFrame = play->gameplayFrames;
    const int ticks = CLAMP(R_UPDATE_RATE, 1, 3);
    sState.ticks60 += ticks;
    const float dt = ticks / 60.0f;
    if (MMWeather_SeasonForPlay(play) == SEASON_WINTER &&
        (!NaturallyDamp(play->sceneId) || MMWeather_IsWinterWater(play))) {
        FieldWetContact_Reset(&sWetContact);
        sState.rain = 0;
        sState.wetness = 0.0f;
        return;
    }
    sState.rain = Rain(play);
    // Accumulation is visibly gradual; drying is slower. No game weather,
    // save data, native water surfaces or player movement are modified.
    if (sState.rain != 0) {
        sState.wetness += dt * (0.045f + 0.18f * (sState.rain / 255.0f));
    } else {
        sState.wetness -= dt * 0.028f;
    }
    sState.wetness = CLAMP(sState.wetness, Eligible(play) && NaturallyDamp(play->sceneId) ? .70f : 0.f, 1.0f);
}

// Animation contact events use native water-walk SFX only in actual
// puddles. Camera motion, repeated draw, grass and underwater footsteps do
// not emit the contact packet or replace the stock audio.
int MMWetSurface_FootContact(PlayState* play, Player* player) {
    if (!play || !player || player != GET_PLAYER(play) || !Eligible(play) || IS_PAUSED(&play->pauseCtx) ||
        IREG(72) != 0 || !(player->actor.bgCheckFlags & BGCHECKFLAG_GROUND) ||
        (player->actor.bgCheckFlags & BGCHECKFLAG_WATER) || player->actor.floorBgId != BGCHECK_SCENE ||
        player->floorSfxOffset > NA_SE_PL_WALK_DIRT - SFX_FLAG || sWetContact.owner != play ||
        sWetContact.scene != play->sceneId || sWetContact.room != play->roomCtx.curRoom.num)
        return false;
    const Actor* actor = &player->actor;
    Vec3f point = actor->world.pos;
    const Vec3f* feet = actor->shape.feetPos;
    const bool leftValid =
        FieldWetContact_FootValid(feet[0].x, feet[0].y, feet[0].z, point.x, actor->floorHeight, point.z);
    const bool rightValid =
        FieldWetContact_FootValid(feet[1].x, feet[1].y, feet[1].z, point.x, actor->floorHeight, point.z);
    if (leftValid || rightValid)
        point = feet[!leftValid || (rightValid && feet[1].y < feet[0].y) ? 1 : 0];
    const bool porous = !NaturallyDamp(play->sceneId) && (!MMFieldEffects_IsClockTown(play->sceneId) ||
                                                          player->floorSfxOffset == NA_SE_PL_WALK_SAND - SFX_FLAG ||
                                                          player->floorSfxOffset == NA_SE_PL_WALK_DIRT - SFX_FLAG);
    return FieldWetContact_Record(&sWetContact, play->gameplayFrames, sState.ticks60 / 3, point.x, point.z,
                                  actor->floorHeight, (unsigned)lroundf(sState.wetness * 255.f), porous);
}

int MMWetSurface_Begin(PlayState* play, Gfx** cursor) {
    // No advancing simulation in draw, including interpolation and pause-buffer recapture.
    // Profile every normal room draw, including Great Bay and the forest routes.
    // Emit even with wetness disabled so on/off measurements share a scene.
    if (play && cursor && *cursor && CVarGetInteger("gEnhancements.FieldWater.Measure", 0) &&
        gSaveContext.gameMode == GAMEMODE_NORMAL && !IS_PAUSED(&play->pauseCtx) &&
        play->gameOverCtx.state == GAMEOVER_INACTIVE && play->roomCtx.curRoom.num >= 0 &&
        play->transitionTrigger == TRANS_TRIGGER_OFF && play->transitionMode == TRANS_MODE_OFF) {
        u32 mode = 512 | (CVarGetInteger(MM_WET_SURFACE_CVAR, 0) ? 1024 : 0);
        if (CVarGetInteger(MM_FIELD_WATER_CVAR("Enabled"), 0))
            mode |= CVarGetInteger(MM_FIELD_WATER_CVAR("Light"), 0)         ? 3
                    : CVarGetInteger(MM_FIELD_WATER_CVAR("Reflections"), 1) ? 2
                                                                            : 1;
        if (CVarGetInteger(MM_FIELD_GRASS_CVAR("Enabled"), 0)) {
            mode |= (CVarGetInteger(MM_FIELD_GRASS_CVAR("Density"), 2) & 3) << 2;
            mode |= (CVarGetInteger(MM_FIELD_GRASS_CVAR("Distance"), 14) & 31) << 4;
        }
        gSPFieldGrass((*cursor)++, 9, mode, play->sceneId);
    }
    const int ground = Eligible(play), buildings = BuildingEligible(play);
    const int lighting = CVarGetInteger(FIELD_SCENE_LIGHT_CVAR, 0) && play && GET_PLAYER(play) &&
                         gSaveContext.gameMode == GAMEMODE_NORMAL && play->gameOverCtx.state == GAMEOVER_INACTIVE &&
                         play->roomCtx.curRoom.num >= 0 && play->transitionTrigger == TRANS_TRIGGER_OFF &&
                         play->transitionMode == TRANS_MODE_OFF && play->activeCamId >= 0 &&
                         play->activeCamId < NUM_CAMS && GET_ACTIVE_CAM(play) &&
                         !(GET_ACTIVE_CAM(play)->stateFlags & CAM_STATE_UNDERWATER);
    const int film = ground || buildings;
    if (!cursor || !*cursor || (!film && !lighting) ||
        (film && (sState.owner != play || sState.scene != play->sceneId || sState.room != play->roomCtx.curRoom.num))) {
        return false;
    }
    s32 floor = 0;
    if (!FloorHeight(play, &floor)) {
        return false;
    }
    ChosenLight lights[MM_WET_SURFACE_LIGHTS];
    NearbyLights(play, lights);
    const u16 wet = film ? (u16)lroundf(sState.wetness * 255.0f) : 0;
    const u16 rain = film ? sState.rain : 0;
    if (wet == 0 && rain == 0 && !lights[0].point) {
        return false;
    }
    gSPFieldGrass((*cursor)++, 13, wet | (rain << 8), film ? sState.ticks60 / 3 : play->gameplayFrames);
    const u16 mode = ground && NaturallyDamp(play->sceneId) ? 6 : MMFieldEffects_IsClockTown(play->sceneId) ? 1 : 2;
    const u16 receiverFlags =
        (mode < 4 || (mode == 6 && buildings))
            ? FIELD_WET_EXPLICIT | (ground ? FIELD_WET_GROUND : 0) | (buildings ? FIELD_WET_BUILDINGS : 0)
            : 0;
    const u16 strike = mode < 4 ? (u16)(MmStormLight(play) << FIELD_STORM_SHIFT) : 0;
    gSPFieldGrass((*cursor)++, 19,
                  mode | receiverFlags | strike | (lighting && lights[0].point && mode < 4 ? FIELD_SCENE_LIGHT : 0),
                  (u32)floor);
    for (unsigned i = 0; ground && i < 2; ++i) {
        const FieldWetImpact* impact = &sWetContact.impact[i];
        const unsigned age = FieldWetContact_Age(impact, sState.ticks60 / 3);
        if (age < FIELD_WET_CONTACT_LIFETIME) {
            gSPFieldGrass((*cursor)++, FIELD_WET_CONTACT, (i << 8) | age, PackPair(impact->x, impact->z));
            gSPFieldGrass((*cursor)++, FIELD_WET_CONTACT_HEIGHT, i, (u32)(s32)impact->y);
        }
    }
    for (u16 i = 0; i < MM_WET_SURFACE_LIGHTS; ++i) {
        const LightPoint* light = lights[i].point;
        if (!light) {
            continue;
        }
        gSPFieldGrass((*cursor)++, 14, i, PackPair(light->x, light->y));
        gSPFieldGrass((*cursor)++, 15, i, PackPair(light->z, light->radius));
        gSPFieldGrass((*cursor)++, 16, i, ((u32)light->color[0] << 16) | ((u32)light->color[1] << 8) | light->color[2]);
    }
    return true;
}

void MMRainLens_Draw(PlayState* play, Gfx** cursor) {
    if (!cursor || !*cursor || !CVarGetInteger(FIELD_RAIN_LENS_CVAR, 0) || !EligibleForContext(play, 0) ||
        IS_PAUSED(&play->pauseCtx) || IREG(72) != 0 || MMWeather_SeasonForPlay(play) == SEASON_WINTER)
        return;
    const u8 rain = Rain(play);
    if (rain)
        gSPFieldGrass((*cursor)++, FIELD_RAIN_LENS, rain, play->state.frames);
}

void MMWetSurface_End(Gfx** cursor) {
    gSPFieldGrass((*cursor)++, 17, 0, 0);
}

void MMWetSurface_Draw(Gfx** cursor) {
    gSPFieldGrass((*cursor)++, 18, 0, 0);
}

int MMDynamicFog_Begin(PlayState* play, Gfx** cursor) {
    const unsigned capture = FogEligible(play);
    if (!cursor || !*cursor || !capture || !sFieldFog.valid || sFieldFog.owner != play ||
        sFieldFog.scene != play->sceneId || sFieldFog.room != play->roomCtx.curRoom.num) {
        return false;
    }
    const Vec3f position = GET_PLAYER(play)->actor.world.pos;
    if (!FieldFogHost_PointValid(position.x, position.y, position.z))
        return false;
    const int season = MMWeather_SeasonForPlay(play);
    const bool cold = season == SEASON_WINTER;
    const int scene = play->sceneId;
    const bool swamp = scene == SCENE_20SICHITAI || scene == SCENE_20SICHITAI2;
    const bool dry = MMFieldWater_IsSummerDry(play);
    const bool frozen = !dry && scene != SCENE_20SICHITAI && scene != SCENE_21MITURINMAE &&
                        (cold || (capture & FIELD_CAPTURE_ENVIRONMENT)) && MMWeather_IsWinterWater(play);
    const bool wooded =
        swamp || scene == SCENE_LOST_WOODS || scene == SCENE_24KEMONOMITI || scene == SCENE_26SARUNOMORI;
    const bool hot = scene == SCENE_00KEIKOKU || scene == SCENE_IKANA || scene == SCENE_IKANAMAE;
    const bool exterior = EligibleForContext(play, 0);
    const u16 weather = FieldEnvironmentHost_Weather(capture, exterior, MmStormLight(play));
    FieldEnvironmentPacket env =
        FieldEnvironmentHost_Packet(capture, gSaveContext.save.time, season, exterior, wooded, hot, !frozen && !dry);
    // The renderer can fill empty lamp slots at the Mayor's courtyard without
    // displacing any native point lights or changing actor-owned lighting.
    if (scene == SCENE_TOWN && (env.flags & 1u))
        env.flags |= 2048u;
    if ((weather & FIELD_FOG_STORM) && !(capture & FIELD_CAPTURE_MIST))
        env.flags |= FIELD_ENV_WITHOUT_MIST;
    if (!(capture & FIELD_CAPTURE_MIST) && !env.flags)
        return false;
    const u16 amount =
        (capture & FIELD_CAPTURE_MIST)
            ? FieldFogHost_DensityAtTime(CVarGetInteger(MM_DYNAMIC_FOG_DENSITY_CVAR, 85), gSaveContext.save.time, false)
            : 1;
    const u16 rain = !exterior || cold ? 0 : Rain(play);
    gSPFieldGrass((*cursor)++, 26, amount | (rain << 8), sFieldFog.ticks60 / 3);
    gSPFieldGrass((*cursor)++, 27, (u16)(s16)position.x, PackPair((s16)position.y, (s16)position.z));
    gSPFieldGrass((*cursor)++, 28, (cold ? 3 : 1) | weather,
                  ((u32)(u16)play->sceneId << 16) | (u16)play->roomCtx.curRoom.num);
    if (env.flags || (weather & FIELD_FOG_STORM)) {
        gSPFieldGrass((*cursor)++, FIELD_ENVIRONMENT, env.flags, env.value);
    }
    ChosenLight lights[MM_WET_SURFACE_LIGHTS];
    NearbyLights(play, lights);
    for (u16 i = 0; i < MM_WET_SURFACE_LIGHTS; ++i) {
        const LightPoint* light = lights[i].point;
        if (!light)
            continue;
        gSPFieldGrass((*cursor)++, 31, i, PackPair(light->x, light->y));
        gSPFieldGrass((*cursor)++, 32, i, PackPair(light->z, light->radius));
        gSPFieldGrass((*cursor)++, 33, i, ((u32)light->color[0] << 16) | ((u32)light->color[1] << 8) | light->color[2]);
    }
    if (sFieldFog.pulseStrength != 0) {
        gSPFieldGrass((*cursor)++, 37, sFieldFog.pulseStrength, sFieldFog.pulseTick);
    }

    // Water is an independent receiver even when the dynamic water option is off.
    const CollisionHeader* header = play->colCtx.colHeader;
    if (!dry && header && header->waterBoxes) {
        unsigned count = 0;
        for (int i = 0; i < header->numWaterBoxes && count < 32; ++i) {
            const WaterBox* box = &header->waterBoxes[i];
            const int room = WATERBOX_ROOM(box->properties);
            if ((room != WATERBOX_ROOM_ALL && room != play->roomCtx.curRoom.num &&
                 (play->roomCtx.prevRoom.num < 0 || room != play->roomCtx.prevRoom.num)) ||
                (box->properties & WATERBOX_FLAG_19) || box->minPos.y <= BGCHECK_Y_MIN || box->xLength <= 0 ||
                box->zLength <= 0) {
                continue;
            }
            ++count;
            gSPFieldGrass((*cursor)++, 34, frozen ? 1 : 0, (s32)box->minPos.y);
            gSPFieldGrass((*cursor)++, 35, box->xLength, (s32)box->minPos.x);
            gSPFieldGrass((*cursor)++, 36, box->zLength, (s32)box->minPos.z);
        }
    }
    return true;
}

void MMDynamicFog_End(Gfx** cursor) {
    gSPFieldGrass((*cursor)++, 29, 0, 0);
}

void MMDynamicFog_Draw(Gfx** cursor) {
    gSPFieldGrass((*cursor)++, 30, 0, 0);
}
