#include "MMWetSurface.h"
#include "global.h"
#include "MMFieldEffects.h"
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
static WetState sState;

static int Eligible(const PlayState* play) {
    if (!play || !CVarGetInteger(MM_WET_SURFACE_CVAR, 0) || !MMFieldEffects_IsOutdoorScene(play->sceneId) ||
        gSaveContext.gameMode != GAMEMODE_NORMAL || play->gameOverCtx.state != GAMEOVER_INACTIVE ||
        play->roomCtx.curRoom.num < 0 || play->transitionTrigger != TRANS_TRIGGER_OFF ||
        play->transitionMode != TRANS_MODE_OFF || play->soaringCsOrSoTCsPlaying ||
        play->csCtx.state != CS_STATE_IDLE ||
        (play->skyboxId != SKYBOX_NORMAL_SKY && play->skyboxId != SKYBOX_3) || play->envCtx.skyboxDisabled ||
        play->activeCamId < 0 || play->activeCamId >= NUM_CAMS || !GET_ACTIVE_CAM(play) ||
        (GET_ACTIVE_CAM(play)->stateFlags & CAM_STATE_UNDERWATER)) {
        return false;
    }
    return true;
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
}

void MMWetSurface_Update(PlayState* play) {
    if (!Eligible(play)) {
        MMWetSurface_Reset();
        return;
    }
    if (sState.owner != play || sState.scene != play->sceneId || sState.room != play->roomCtx.curRoom.num ||
        (sState.frameValid && play->gameplayFrames < sState.lastFrame)) {
        MMWetSurface_Reset();
        sState.owner = play;
        sState.scene = play->sceneId;
        sState.room = play->roomCtx.curRoom.num;
    }
    if (IS_PAUSED(&play->pauseCtx) || IREG(72) != 0 ||
        (sState.frameValid && play->gameplayFrames == sState.lastFrame)) {
        return;
    }
    sState.frameValid = true;
    sState.lastFrame = play->gameplayFrames;
    const int ticks = CLAMP(R_UPDATE_RATE, 1, 3);
    sState.ticks60 += ticks;
    const float dt = ticks / 60.0f;
    if (MMWeather_SeasonForPlay(play) == SEASON_WINTER) {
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
    sState.wetness = CLAMP(sState.wetness, 0.0f, 1.0f);
}

int MMWetSurface_Begin(PlayState* play, Gfx** cursor) {
    // No advancing simulation in draw, including interpolation and pause-buffer recapture.
    if (!cursor || !*cursor || !Eligible(play) || sState.owner != play || sState.scene != play->sceneId ||
        sState.room != play->roomCtx.curRoom.num) {
        return false;
    }
    s32 floor = 0;
    if (!FloorHeight(play, &floor)) {
        return false;
    }
    ChosenLight lights[MM_WET_SURFACE_LIGHTS];
    NearbyLights(play, lights);
    const u16 wet = (u16)lroundf(sState.wetness * 255.0f);
    if (wet == 0 && sState.rain == 0 && !lights[0].point) {
        return false;
    }
    gSPFieldGrass((*cursor)++, 13, wet | ((u16)sState.rain << 8), sState.ticks60 / 3);
    gSPFieldGrass((*cursor)++, 19, MMFieldEffects_IsClockTown(play->sceneId) ? 1 : 2, (u32)floor);
    for (u16 i = 0; i < MM_WET_SURFACE_LIGHTS; ++i) {
        const LightPoint* light = lights[i].point;
        if (!light) {
            continue;
        }
        gSPFieldGrass((*cursor)++, 14, i, PackPair(light->x, light->y));
        gSPFieldGrass((*cursor)++, 15, i, PackPair(light->z, light->radius));
        gSPFieldGrass((*cursor)++, 16, i, ((u32)light->color[0] << 16) |
                      ((u32)light->color[1] << 8) | light->color[2]);
    }
    return true;
}

void MMWetSurface_End(Gfx** cursor) {
    gSPFieldGrass((*cursor)++, 17, 0, 0);
}

void MMWetSurface_Draw(Gfx** cursor) {
    gSPFieldGrass((*cursor)++, 18, 0, 0);
}
