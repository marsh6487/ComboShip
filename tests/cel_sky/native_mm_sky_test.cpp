// Execute MM's production sky command gate and weather transport, without
// native assets. The MM moon remains owned by Environment_Draw.
#include "combo/render/FieldSkyHost.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>

enum {
  SKYBOX_NORMAL_SKY = 1,
  SKYBOX_3 = 3,
  GAMEMODE_NORMAL = 0,
  CS_STATE_IDLE = 0,
  LIGHT_SETTING_OVERRIDE_NONE = 0,
  CAM_STATE_UNDERWATER = 1
};
enum {
  PRECIP_RAIN_MAX,
  PRECIP_RAIN_CUR,
  PRECIP_SNOW_CUR,
  PRECIP_SNOW_MAX,
  PRECIP_SOS_MAX
};
struct PlayState {
  unsigned skyboxId = SKYBOX_NORMAL_SKY, sceneId = 1, gameplayFrames = 123;
  struct {
    unsigned precipitation[5]{};
    bool skyboxDisabled = false, customSkyboxFilter = false;
    unsigned lightSettingOverride = LIGHT_SETTING_OVERRIDE_NONE;
  } envCtx;
  struct {
    unsigned state = CS_STATE_IDLE;
  } csCtx;
  struct {
    unsigned stateFlags = 0;
  } camera;
};
struct {
  unsigned gameMode = GAMEMODE_NORMAL;
} gSaveContext;
unsigned sMmSkyFrame = 9000, CURRENT_TIME = 32768;
FieldSkyHostWeatherState sMmSkyWeather{};
bool enabled = true;
unsigned scriptedRain = 0;
float overcast = 0.f;
int CVarGetInteger(const char *, int) { return enabled; }
bool MMFieldEffects_IsOutdoorScene(unsigned scene) { return scene != 0; }
int MMWeather_SeasonForPlay(PlayState *) { return 1; }
unsigned MMWeather_RainDensity() { return scriptedRain; }
float MMWeather_Overcast() { return overcast; }
unsigned MmStormLight(PlayState *) { return 4; }
#define GET_ACTIVE_CAM(play) (&(play)->camera)
struct Packet {
  unsigned command, arg, value;
};
std::vector<Packet> packets;
unsigned displayIndex = 0;
#define POLY_OPA_DISP displayIndex
void gSPFieldGrass(unsigned, unsigned command, unsigned arg, unsigned value) {
  packets.push_back({command, arg, value});
}
void DrawSky(PlayState *play) { /* NATIVE_MM_SKY_PHASE */ }
int main() {
  PlayState play;
  auto draw = [&] {
    packets.clear();
    DrawSky(&play);
  };
  // The native raindrop count starts at zero during scene entry. The live
  // Song of Storms or weather target still owns the initial atmosphere.
  play.envCtx.precipitation[PRECIP_RAIN_MAX] = 60;
  draw();
  assert(packets.size() == 2 && packets[0].command == FIELD_SKY_DRAW);
  assert(packets[0].arg == FieldSkyHost_Flags(255, 1, 1, 4));
  assert(packets[0].value == sMmSkyFrame &&
         packets[1].command == FIELD_SKY_COLOR);
  assert(packets[1].arg == CURRENT_TIME && packets[1].value == 0xCCE6FFu);
  play.sceneId = 2;
  play.gameplayFrames = 0;
  ++sMmSkyFrame;
  draw();
  assert(packets[0].value == sMmSkyFrame && (packets[0].arg & 255u) == 255u);
  play.envCtx.precipitation[PRECIP_RAIN_MAX] = 0;
  play.envCtx.precipitation[PRECIP_SOS_MAX] = 60;
  ++sMmSkyFrame;
  draw();
  assert((packets[0].arg & 255u) == 255u);
  play.envCtx.precipitation[PRECIP_SOS_MAX] = 0;
  ++sMmSkyFrame;
  draw();
  assert((packets[0].arg & 255u) == 251u);
  draw(); // an interpolated render must not advance the transition
  assert((packets[0].arg & 255u) == 251u);
  sMmSkyFrame += 63;
  draw();
  assert((packets[0].arg & 255u) == 0u);
  play.camera.stateFlags = CAM_STATE_UNDERWATER;
  draw();
  assert(packets.empty());
  play.camera.stateFlags = 0;
  play.sceneId = 0;
  draw();
  assert(packets.empty());
  play.sceneId = 2;
  play.envCtx.customSkyboxFilter = true;
  draw();
  assert(packets.empty());
  play.envCtx.customSkyboxFilter = false;
  enabled = false;
  draw();
  assert(packets.empty());
  std::puts("cel native MM sky phase: PASS (native rain targets, continuous "
            "phase, weather smoothing, outdoor guards)");
}
