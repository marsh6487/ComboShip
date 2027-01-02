// Execute the native Play_Draw sky phase, including current host timing calls.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <cassert>
#include <cstdint>
#include "combo/render/FieldSkyHost.h"
struct GraphicsContext {};
struct Vec3f {
    float x, y, z;
};
using u32 = uint32_t;
struct Color_RGB8 {
    uint8_t r, g, b;
};
constexpr int CAM_SET_PREREND_FIXED = 1;
struct Camera {
  int setting = CAM_SET_PREREND_FIXED;
  unsigned unk_14C = 0;
};
enum SceneID {
    SCENE_HYRULE_FIELD, SCENE_MARKET_ENTRANCE_DAY, SCENE_MARKET_ENTRANCE_NIGHT,
    SCENE_MARKET_DAY, SCENE_MARKET_NIGHT, SCENE_BACK_ALLEY_DAY, SCENE_BACK_ALLEY_NIGHT,
    SCENE_MARKET_RUINS, SCENE_MARKET_ENTRANCE_RUINS, SCENE_BAZAAR
};
struct MeshHeader {
  struct {
    unsigned type = 1;
  } base;
};
MeshHeader marketMesh;
struct PlayState {
    SceneID sceneNum = SCENE_HYRULE_FIELD;
    int skyboxId = 1;
    struct {
        bool skyboxDisabled = false, sunMoonDisabled = false, indoors = false;
        bool customSkyboxFilter = false;
        unsigned unk_17 = 0, unk_18 = 0, unk_19 = 0;
        int skyboxBlend = 0;
        unsigned unk_EE[3] = {}, unk_F2[1] = {};
    } envCtx;
    struct {
        int unk_140 = 0;
    } skyboxCtx;
    struct {
        Vec3f eye{};
        void *projectionPtr = nullptr, *projectionFlippedPtr = nullptr,
             *viewingPtr = nullptr;
    } view;
    struct {
        int state = 0;
    } csCtx;
    struct {
      struct {
        MeshHeader *meshHeader = &marketMesh;
      } curRoom;
    } roomCtx;
    Camera camera;
    unsigned gameplayFrames = 123;
};
#include "soh/mods/market_weather.h"
constexpr int SKYBOX_NORMAL_SKY = 1, SKYBOX_UNSET_1D = 29, SKYBOX_CUTSCENE_MAP = 2;
constexpr int GAMEMODE_NORMAL = 0;
struct {
    int gameMode = GAMEMODE_NORMAL;
    unsigned dayTime = 32768;
} gSaveContext;
bool dynamicSky = false, moonChanged = false, render3D = false;
int season = 1;
unsigned strike = 4;
unsigned sOotSkyFrame = 4567;
FieldSkyHostWeatherState sOotSkyWeather{};
Color_RGB8 customMoon{ 255, 80, 170 };
#define CVAR_COSMETIC(name) name
#define CVAR_ENHANCEMENT(name) name
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define GET_ACTIVE_CAM(play) (&(play)->camera)
int CVarGetInteger(const char* key, int fallback) {
    if (std::string(key) == FIELD_SKY_CVAR)
        return dynamicSky;
    if (std::string(key) == "3DSceneRender")
        return render3D;
    if (std::string(key) == "World.Moon.Changed")
        return moonChanged;
    return fallback;
}
Color_RGB8 CVarGetColor24(const char* key, Color_RGB8 fallback) {
    return std::string(key) == "World.Moon.Value" ? customMoon : fallback;
}
int SeasonWeather_SeasonForPlay(PlayState*) {
    return season;
}
unsigned OotStormLight(PlayState*) {
    return strike;
}
struct Packet {
    unsigned command, arg, value;
};
std::vector<Packet> packets;
unsigned displayIndex = 0;
constexpr unsigned G_MTX_NOPUSH = 0, G_MTX_LOAD = 1, G_MTX_MUL = 0,
                   G_MTX_PROJECTION = 4;
unsigned cameraMatrices = 0;
void gSPMatrix(unsigned, void *, unsigned flags) {
  assert(flags == (G_MTX_LOAD | G_MTX_PROJECTION) || flags == G_MTX_PROJECTION);
  ++cameraMatrices;
}
#define POLY_OPA_DISP displayIndex
void gSPFieldGrass(unsigned, unsigned command, unsigned arg, unsigned value) {
    packets.push_back({ command, arg, value });
}
int hregs[100]{};
#define HREG(i) hregs[i]
std::vector<std::string> events;
std::vector<bool> dynamicMoonCalls;
int FrameTiming_BeginSpan() {
    return 0;
}
void FrameTiming_EndNamedSpan(const char*, const char*, int) {
}
template <class... Args> void Environment_UpdateSkybox(Args...) {
}
template <class... Args> void SkyboxDraw_Draw(Args...) {
    events.push_back("skybox");
}
void Environment_DrawSunAndMoon(PlayState*, bool dynamicMoon) {
    events.push_back("sun");
    dynamicMoonCalls.push_back(dynamicMoon);
}
void GameInteractor_ExecuteOnPlayDrawSkyGradient(void*) {
    events.push_back("gradient");
}
void GameInteractor_ExecuteOnPlayDrawSky(void*) {
    events.push_back("stars");
}
void GameInteractor_ExecuteOnPlayDrawSkyClouds(void*) {
    events.push_back("clouds");
}
void DrawNativeSkyPhase(PlayState* play) {
    GraphicsContext context, *gfxCtx = &context;
    int drawPhase = 0; /* NATIVE_SKY_PHASE */
}
int main() {
    PlayState play;
    const std::vector<std::string> native{ "skybox", "gradient", "stars", "clouds", "sun" };
    auto draw = [&](bool independentWeather = true) {
      if (independentWeather)
        sOotSkyWeather = {};
      events.clear();
      packets.clear();
      cameraMatrices = 0;
      dynamicMoonCalls.clear();
      DrawNativeSkyPhase(&play);
      // A native moon replacement may be requested only when the overlay was
      // actually submitted. Otherwise the native moon must remain the fallback.
      const bool nativeSunMoon =
          !play.envCtx.sunMoonDisabled && (hregs[80] != 10 || (hregs[90] & 2));
      if (!nativeSunMoon) {
        assert(dynamicMoonCalls.empty());
      } else {
        assert(dynamicMoonCalls.size() == 1);
        assert(dynamicMoonCalls.front() == !packets.empty());
      }
    };
    draw();
    assert(events == native && packets.empty());
    dynamicSky = true;
    play.envCtx.unk_EE[1] = 15;
    draw();
    assert(events == native && packets.size() == 2);
    assert(packets[0].command == FIELD_SKY_DRAW);
    assert(packets[0].arg == FieldSkyHost_Flags(127, season, 0, strike));
    assert(packets[0].value == sOotSkyFrame && cameraMatrices == 0);
    assert(packets[1].command == FIELD_SKY_COLOR && packets[1].arg == gSaveContext.dayTime);
    assert(packets[1].value == 0xCCE6FFu);
    play.envCtx.unk_18 = 1;
    play.envCtx.unk_19 = 3;
    play.envCtx.skyboxBlend = 191;
    draw();
    assert(packets.size() == 2 && packets[0].arg == FieldSkyHost_Flags(191, season, 0, strike));
    play.envCtx.customSkyboxFilter = true;
    draw();
    assert(packets.empty() && !dynamicMoonCalls.front());
    play.envCtx.customSkyboxFilter = false;
    play.envCtx.unk_18 = play.envCtx.unk_19 = play.envCtx.skyboxBlend = 0;
    moonChanged = true;
    draw();
    assert(packets.size() == 2 && packets[1].value == 0xFF50AAu);
    moonChanged = false;
    draw();
    assert(packets[1].value == 0xCCE6FFu);
    season = 3;
    draw();
    assert(packets.size() == 2 && (packets[0].arg & 255u) == 0);
    season = 1;
    play.envCtx.unk_EE[2] = 1;
    draw();
    assert(packets.size() == 2 && (packets[0].arg & 255u) == 0);
    play.envCtx.unk_EE[2] = 0;
    play.envCtx.indoors = true;
    draw();
    assert(packets.empty());
    // Exercise the real six-scene exterior list, including indoor-lit Market
    // assets that lack the native Gameplay Field Keep sun/moon objects.
    play.envCtx.sunMoonDisabled = true;
    play.envCtx.unk_EE[1] = 2;
    play.envCtx.unk_EE[0] = 30;
    const std::vector<std::string> noSun{ "skybox", "gradient", "stars", "clouds" };
    for (auto scene : { SCENE_MARKET_ENTRANCE_DAY, SCENE_MARKET_ENTRANCE_NIGHT, SCENE_MARKET_DAY,
                        SCENE_MARKET_NIGHT, SCENE_BACK_ALLEY_DAY, SCENE_BACK_ALLEY_NIGHT }) {
        play.sceneNum = scene;
        render3D = false;
        draw();
        assert(packets.empty() && events == noSun);
        render3D = true;
        draw();
        assert(packets.size() == 2 && packets[0].arg == FieldSkyHost_Flags(255, season, 0, strike));
        assert(events == noSun && dynamicMoonCalls.empty() &&
               cameraMatrices == 2);
        assert(packets[1].value == (FIELD_SKY_MARKET_BACKGROUND | 0xCCE6FFu));
        // Entering a new scene resets gameplayFrames, not the visual sky phase.
        play.gameplayFrames = 0;
        draw();
        assert(packets[0].value == sOotSkyFrame);
        ++sOotSkyFrame;
        draw();
        assert(packets[0].value == sOotSkyFrame);
        // Live toggle off and story filters retain the fallback even in 3D.
        // Replaced room commands may still disable the native skybox or name
        // an old pre-rendered skybox. Neither may block the independent sky.
        dynamicSky = false;
        draw();
        assert(packets.empty());
        dynamicSky = true;
        play.envCtx.skyboxDisabled = true;
        draw();
        assert(packets.size() == 2 && cameraMatrices == 2);
        assert(packets[1].value & FIELD_SKY_MARKET_BACKGROUND);
        play.envCtx.skyboxDisabled = false;
        play.envCtx.customSkyboxFilter = true;
        draw();
        assert(packets.empty());
        play.envCtx.customSkyboxFilter = false;
        play.skyboxId = 4;
        draw();
        assert(packets.size() == 2 && cameraMatrices == 2);
        // Actually 3D archive-replaced rooms need not enable 3DSceneRender.
        render3D = false;
        marketMesh.base.type = 0;
        draw();
        assert(packets.size() == 2 && cameraMatrices == 2);
        marketMesh.base.type = 2;
        draw();
        assert(packets.size() == 2);
        marketMesh.base.type = 1;
        play.camera.setting = 0;
        draw();
        assert(packets.size() == 2);
        play.camera.setting = CAM_SET_PREREND_FIXED;
        draw();
        assert(packets.empty());
        render3D = true;
        play.skyboxId = SKYBOX_CUTSCENE_MAP;
        draw();
        assert(packets.empty());
        play.skyboxId = SKYBOX_NORMAL_SKY;
        play.roomCtx.curRoom.meshHeader = nullptr;
        draw();
        assert(packets.empty());
        play.roomCtx.curRoom.meshHeader = &marketMesh;
    }
    play.envCtx.unk_EE[0] = 0;
    play.envCtx.unk_F2[0] = 15;
    draw();
    assert(packets.size() == 2 && (packets[0].arg & 255u) == 127);
    play.envCtx.unk_F2[0] = 0;
    draw();
    assert(packets.size() == 2 && (packets[0].arg & 255u) == 17);
    for (auto scene : { SCENE_MARKET_RUINS, SCENE_MARKET_ENTRANCE_RUINS, SCENE_BAZAAR }) {
        play.sceneNum = scene;
        draw();
        assert(packets.empty());
    }
    play.sceneNum = SCENE_HYRULE_FIELD;
    play.envCtx.sunMoonDisabled = false;
    play.envCtx.indoors = false;
    play.envCtx.unk_EE[0] = 30;
    play.envCtx.unk_EE[1] = 0;
    draw();
    assert(packets.size() == 2 && (packets[0].arg & 255u) == 255);
    assert(cameraMatrices == 0 &&
           !(packets[1].value & FIELD_SKY_MARKET_BACKGROUND));
    play.envCtx.unk_EE[0] = 0;
    render3D = false;
    play.camera.unk_14C = 0x100;
    draw();
    assert(packets.empty());
    play.camera.unk_14C = 0;
    play.csCtx.state = 1;
    draw();
    assert(packets.empty());
    play.csCtx.state = 0;
    play.skyboxId = SKYBOX_CUTSCENE_MAP;
    draw();
    assert(packets.empty());
    play.skyboxId = SKYBOX_NORMAL_SKY;
    hregs[80] = 10;
    draw();
    assert(packets.empty() && dynamicMoonCalls.empty());
    hregs[90] = 2;
    draw();
    assert(packets.empty() && dynamicMoonCalls.size() == 1 && !dynamicMoonCalls.front());
    hregs[80] = hregs[90] = 0;
    play.envCtx.sunMoonDisabled = true;
    draw();
    assert(packets.empty());
    // Crossing into another scene with a newly resolved rain target must
    // preserve the outgoing sheet and interpolate in simulation ticks.
    play.envCtx.sunMoonDisabled = false;
    play.envCtx.unk_EE[0] = play.envCtx.unk_EE[1] = 0;
    draw();
    assert((packets[0].arg & 255u) == 0u);
    play.sceneNum = SCENE_MARKET_ENTRANCE_DAY;
    render3D = true;
    play.envCtx.unk_EE[0] = 30;
    play.gameplayFrames = 0;
    ++sOotSkyFrame;
    draw(false);
    assert((packets[0].arg & 255u) == 4u);
    draw(false); // render more than once at the same tick
    assert((packets[0].arg & 255u) == 4u);
    sOotSkyFrame += 63;
    draw(false);
    assert((packets[0].arg & 255u) == 255u);
    play.sceneNum = SCENE_MARKET_DAY;
    ++sOotSkyFrame;
    draw(false);
    assert((packets[0].arg & 255u) == 255u);
    std::puts("cel native sky phase: PASS (native ordering, opt-in packets, "
              "moon tint/reset, persistent weather, world phase and legacy 3D "
              "Market routing)");
}
