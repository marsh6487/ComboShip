#include "fast/FieldDynamicRain.h"
#include "fast/FieldFog.h"
#include <cassert>
#include <cstdio>

using namespace Fast::FieldFog;
namespace {
struct Vertex {
  float wx, wy, wz;
};
struct View {
  int x, y, width, height;
};
struct Color {
  int r, g, b;
};
void Start(Capture &c, unsigned game, int x = 1579, int z = -2400) {
  c.FrameReset();
  c.Begin(1, 12);
  c.Player(uint16_t(x), (200u << 16) | uint16_t(z));
  c.Context(game, 0x6C0000);
  assert(c.Capturing());
}
void Camera(Capture &c) {
  float p[4][4]{};
  p[0][0] = 1.3f;
  p[1][1] = 1.73f;
  p[2][2] = p[2][3] = -1.f;
  p[3][2] = -12.f;
  assert(c.Camera(p, 1.f, View{0, 0, 320, 240}, Color{50, 80, 100}));
}
} // namespace
int main() {
  for (unsigned game : {0u, 1u}) {
    Capture weather;
    const unsigned low = 35u << FIELD_FOG_HEIGHT_SHIFT;
    Start(weather, game | low | FIELD_FOG_STORM | (23u << FIELD_STORM_SHIFT));
    assert(weather.game == game && !weather.cavern && !weather.cold);
    weather.Environment(1024u, 95u << 24);
    Camera(weather);
    weather.Close();
    assert(weather.Ready() && weather.batch.params.lightColor[0][3] == 2048.f);
    assert(!weather.Mist() &&
           std::abs(weather.batch.shelter.origin[2] - .65f) < .001f);
    Fast::FieldRain::WeatherColumns rain;
    weather.IlluminateRain(rain);
    assert(rain.batch.light > 1.7f && !weather.moving.count);
    Start(weather, game);
    assert(!weather.storm && !weather.strikeActive &&
           weather.heightScale == 1.f);
    weather.batch.params.wetness[1] = 1.f;
    Camera(weather);
    weather.Close();
    ++weather.tick;
    weather.WeatherWind(80, -50);
    auto x = weather.driftX;
    assert(x != 0.f);
    weather.WeatherWind(80, -50);
    assert(weather.driftX == x);
    Start(weather, 6u | low | FIELD_FOG_STORM | (15u << FIELD_STORM_SHIFT));
    assert(weather.cavern && weather.heightScale == 1.f && !weather.storm &&
           weather.driftX == 0.f);
  }
  puts("PASS both games: native flash without lamps, outdoor height, frozen "
       "wind clock and room resets");
  Fast::FieldWater::Batch pool;
  pool.Begin(512, 0, 0.f);
  pool.Bounds(10, FIELD_WATER_POISON, 0);
  pool.Bounds(11, 3200, -2000);
  pool.Bounds(12, 4000, 800);
  assert(pool.params.wetness[3] == 1.f && pool.count == 1);
  assert(pool.IsSurface(Vertex{-100, 0, 1200}, Vertex{-150, 0, 1300},
                        Vertex{-200, 0, 1200}, false, true, ""));
  // Exact native road/swamp tiles, including edges beyond swim bounds.
  for (auto name : {"Z2_20SICHITAI/Z2_20SICHITAI_room_00Tex_01CB88",
                    "Z2_20SICHITAI/Z2_20SICHITAITex_00F360",
                    "Z2_20SICHITAI/Z2_20SICHITAI_room_02Tex_00DCE0",
                    "Z2_20SICHITAI2/Z2_20SICHITAI2Tex_00D8F0",
                    "Z2_24KEMONOMITI/Z2_24KEMONOMITITex_002730"}) {
    const std::string material = std::string("@mm:alt/scenes/nonmq/") + name;
    const float y = material.find("24KEMONOMITI") == material.npos ? 0.f : -190.f;
    const Vertex a{10000, y, 10000}, b{10200, y, 10000}, d{10000, y, 10200};
    pool.Begin(0, 0, 0.f);
    pool.Policy(FIELD_ROOM_SWAMP);
    assert(pool.Material(a, b, d, false, true, material, false) == 0.f);
    assert(pool.Material(a, b, d, false, true, "redirected_hd_texture", false,
                         Fast::FieldWater::RegionalPoolCode(material)) == 0.f);
    assert(pool.Material(a, b, d, false, true, material, true) == -1.f);
    assert(pool.Material(a, b, d, false, true, "scenes/nonmq/Z2_20SICHITAI/grass", false) == -1.f);
    pool.Policy(FIELD_ROOM_SWAMP | FIELD_ROOM_DRY);
    assert(pool.Material(a, b, d, false, true, material, false) == -2.f);
    assert(pool.Material(a, b, Vertex{10000,y+100,10200}, false,true,material,false) == -1.f);
    pool.Begin(FIELD_SURFACE_ICE, 0, 0.f);
    pool.Policy(FIELD_ROOM_SWAMP);
    assert(pool.Material(a,b,d,false,true,material,false) == 4.f);
  }
  pool.Begin(FIELD_SURFACE_ACTOR, 0, 0.f);
  pool.ActorStyle(FIELD_WATER_POISON | FIELD_WATER_NATIVE_DEPTH);
  assert(pool.params.wetness[3] == 1.f && pool.nativeDepthOverlay);
  pool.vertices.push_back({});
  assert(pool.OverlayMode());
  pool.Begin(FIELD_SURFACE_ACTOR, 0, 0.f);
  assert(!pool.nativeDepthOverlay && pool.params.wetness[3] == 0.f);
  std::puts("PASS native swamp/road materials, dry omission and Woodfall actor styles");
  pool.Begin(0, 0, 0.f);
  assert(pool.params.wetness[3] == 0.f && !pool.count);
  pool.Bounds(10, 0, 0);
  assert(pool.params.wetness[3] == 0.f);
  pool.Begin(FIELD_SURFACE_ICE, 0, 0.f);
  pool.Bounds(10, FIELD_WATER_POISON, 0);
  assert(pool.params.wetness[3] == 0.f);
  for (unsigned game : {0u, 1u}) {
    Capture independent;
    Start(independent, game);
    independent.Environment(
        1024u | 1u | FIELD_EMITTER_FIRE | FIELD_EMITTER_MAGIC, 100u << 24);
    auto gains = independent.batch.shelter.effectStrength;
    gains[0] = 0.4f;
    gains[10] = 0.f;
    independent.SetEffectStrength(gains);
    Camera(independent);
    independent.Close();
    independent.Emitter(FIELD_EMITTER_POSITION, 0, (60u << 16) | uint16_t(-180),
                        1.f);
    independent.Emitter(FIELD_EMITTER_COLOR, FIELD_EMITTER_FIRE | 120u,
                        0xFF8000FFu, 1.f);
    assert(independent.moving.count == 0);
    independent.Emitter(FIELD_EMITTER_POSITION, 0, (60u << 16) | uint16_t(-180),
                        1.f);
    independent.Emitter(FIELD_EMITTER_COLOR, FIELD_EMITTER_MAGIC | 120u,
                        0x4080FFFFu, 1.f);
    assert(independent.moving.count == 1 &&
           independent.batch.shelter.effectStrength[0] == .4f);
    independent.FrameReset();
    assert(independent.batch.shelter.effectStrength[0] == 1.f);
  }
  puts("PASS independent actor/light strengths in both game packets and reset");
  Capture c;
  const uint32_t night = (85u << 24) | (2u << 16);
  const unsigned town = 2048u | 1024u | 1u;
  Start(c, 1, 1100, -1570);
  c.Environment(0, night);
  c.Environment(town, 0u);
  c.Environment(town, night | (7u << 16));
  assert(!c.environment && c.Mist());
  c.Environment(town, night);
  assert(!c.Mist() && c.courtyard);
  assert(c.NeedsCameraOrGeometry() && !c.NeedsGeometry());
  Camera(c);
  assert(!c.NeedsCameraOrGeometry());
  c.Add(Vertex{800, 200, -2000}, Vertex{1400, 200, -2000},
        Vertex{1100, 200, -1500});
  assert(!c.rasterCells);
  c.Light(31, 0, (963u << 16) | 322u);
  c.Light(32, 0, (uint32_t(uint16_t(-1932)) << 16) | 240u);
  c.Light(33, 0, 0x14C0FF);
  c.Close();
  assert(c.Ready());
  // A real point next to one anchor wins. The other three remain in
  // the fixed bank, but their rain copies are masked in the surface pass.
  assert(c.batch.shelter.origin[3] == 3.f && c.batch.shelter.origin[1] == 14.f);
  auto &u = c.batch.params;
  assert(u.lightColor[0][2] == 1.f && u.lightPosition[0][3] == 4.f);
  assert(u.lightColor[0][3] == 1.f && u.lightColor[1][3] == 0.f &&
         u.lightColor[2][3] == 2.f);
  assert(std::abs(u.lightColor[3][3] - .85f) < .001f);
  for (unsigned i = 1; i < 4; ++i) {
    assert(c.LightValid(i));
    assert(std::abs(u.lightPosition[i][0] - u.lightPosition[0][0]) > 1.f);
  }
  Fast::FieldRain::WeatherColumns rain;
  c.IlluminateRain(rain);
  assert(rain.batch.params.lightPosition[0][3] > 8.f &&
         rain.batch.params.lightColor[0][3] == 0.f);
  Fast::FieldWater::Uniforms other{};
  c.CopyLights(other);
  assert(other.lightPosition[0][3] == 0.f);
  assert(!c.HasLights());

  // Native Z2_TOWN room 0. Door at (1100,200,-2020), side walls at
  // x=800/1400, pennant post at (1146,200,-1712). Repeat with every
  // original slot occupied to catch courtyard blackouts during spells.
  for (unsigned used = 0; used <= 4; ++used) {
    Start(c, 1, 1100, -1570);
    c.Environment(town | FIELD_EMITTER_FAIRY, night);
    Camera(c);
    for (unsigned i = 0; i < used; ++i) {
      c.Light(31, i, ((1060u + 20 * i) << 16) | 260u);
      c.Light(32, i, (uint32_t(uint16_t(-1700)) << 16) | 150u);
      c.Light(33, i, 0x4080ffu);
    }
    c.Close();
    const auto &bank = c.batch.shelter;
    assert(c.Ready() && !c.Mist() && bank.origin[3] == 4.f);
    assert(unsigned(bank.origin[1]) == (15u & (15u << used)));
    bool quadrants[4]{};
    for (unsigned i = 0; i < 4; ++i) {
      const auto *v = bank.top + 36 + 4 * i;
      const float x = v[0] * 60.f, north = v[1] * 60.f, up = v[2] * 60.f;
      assert(x > 800 && x < 1400 && north > 1400 && north < 2000 && up > 290 &&
             up < 360);
      assert(std::abs(v[3] - std::sqrt(.85f)) < .001f);
      quadrants[(x > 1100) + 2 * (north > 1700)] = true;
      if (i < used)
        assert(u.lightPosition[i][3] == 2.5f && u.lightColor[i][2] == 1.f);
    }
    for (bool lit : quadrants)
      assert(lit);
    if (used) {
      c.Emitter(FIELD_EMITTER_POSITION, 1060, (260u << 16) | uint16_t(-1700),
                1.f);
      c.Emitter(FIELD_EMITTER_COLOR, FIELD_EMITTER_FAIRY | 150u, 0x4080ffffu,
                1.f);
      assert(c.Ready() && c.moving.count == 1 && bank.origin[3] == 4.f);
      assert(unsigned(bank.origin[1]) == ((15u & (15u << used)) | 1u));
    }
  }
  Start(c, 1, 1100, 400);
  c.Environment(town, night);
  Camera(c);
  c.Close();
  assert(!c.Ready() && !c.batch.shelter.origin[3]);
  Start(c, 1, 1100, -1570);
  c.Environment(1024u | 1u, night);
  Camera(c);
  c.Close();
  assert(!c.Ready() && !c.batch.shelter.origin[3]);
  Start(c, 1);
  assert(!c.environment && !u.lightColor[0][3] && !c.courtyard);
  c.Environment(town, night | 32768u);
  c.Close();
  assert(!c.LightValid(0) && !c.batch.shelter.origin[3]);
  Start(c, 0);
  c.Environment(town, night);
  c.Close();
  assert(!c.courtyard && !c.LightValid(0) && !c.batch.shelter.origin[3]);
  Start(c, 0);
  c.Environment(1024u | 4u | 1u, night);
  Camera(c);
  c.Close();
  assert(!c.Ready()); // No lamps or water boxes, no reason to copy the
                      // framebuffer.
  Start(c, 6);
  c.Environment(town, night);
  assert(c.Mist() && !c.environment);
  for (int ice = 0; ice < 2; ++ice) {
    Start(c, ice ? 2 : 0);
    c.Environment(4u | 1024u, night);
    c.WaterBounds(34, ice, 200);
    c.WaterBounds(35, 600, 1300);
    c.WaterBounds(36, 600, -2700);
    Camera(c);
    c.Close();
    assert(c.Ready());
    const auto &tile = c.batch.fogGrid[64 * Size + 64];
    assert(tile[2] == 1.f && tile[1] == (ice ? 0.f : 1.f));
  }
  // Actor draw commands arrive on OPA after room close and before the
  // translucent rain / lighting draw. They must never take slots 0..3.
  Start(c, 1);
  c.Environment(1024u | FIELD_EMITTER_FIRE, night);
  Camera(c);
  auto shot = [&](int x, unsigned source, unsigned rgba) {
    c.Emitter(FIELD_EMITTER_POSITION, uint16_t(x), (60u << 16) | uint16_t(-180),
              .5f);
    c.Emitter(FIELD_EMITTER_COLOR, uint16_t(source | 225u), rgba, .5f);
  };
  shot(5, FIELD_EMITTER_FIRE, 0xff5012ff);
  c.Close();
  shot(5, FIELD_EMITTER_FAIRY, 0xff5012ff);
  shot(5, FIELD_EMITTER_FIRE, 0xff501200);
  shot(5, FIELD_EMITTER_FIRE | FIELD_EMITTER_MAGIC, 0xff5012ff);
  c.Emitter(FIELD_EMITTER_COLOR, FIELD_EMITTER_FIRE | 225u, 0xff5012ff, .5f);
  assert(!c.Ready() && !c.moving.count);
  c.Emitter(FIELD_EMITTER_FROM, uint16_t(-90), (60u << 16) | uint16_t(-180),
            .5f);
  shot(-30, FIELD_EMITTER_FIRE, 0xff5012ff);
  assert(c.Ready() && !c.Mist());
  const auto &packet = c.batch.shelter;
  assert(packet.origin[0] == 1.f && packet.top[0] == -1.f &&
         packet.top[1] == 3.f && packet.top[2] == 1.f);
  assert(packet.top[3] == 3.75f && packet.top[4] == 1.f &&
         packet.top[7] == 1.f);
  assert(u.lightColor[0][3] == 1024.f);
  c.IlluminateRain(rain);
  assert(rain.moving.count == 1 && rain.movingStrength > .84f);
  rain.ClearLamps();
  assert(!rain.moving.count);
  shot(-61, FIELD_EMITTER_FIRE, 0xff5012ff);
  assert(c.moving.count == 1);
  for (int i = 1; i < 40; ++i)
    shot(32 * i, FIELD_EMITTER_FIRE, 0xff5012ff);
  assert(c.moving.count == 4 && c.Ready());
  for (unsigned i = 0; i < 4; ++i)
    assert(!c.LightValid(i));
  Start(c, 6);
  c.Environment(1024u | FIELD_EMITTER_MASK, night);
  Camera(c);
  c.Close();
  assert(!c.Ready() && !c.moving.count);
  shot(15, FIELD_EMITTER_FORM, 0xFF0022C0);
  assert(c.Ready() && u.lightColor[0][3] == 1024.f);
  Start(c, 1);
  c.Environment(town | FIELD_EMITTER_MASK, night);
  Camera(c);
  c.Close();
  auto fixed = c.batch.params;
  shot(120, FIELD_EMITTER_FIRE, 0xff5012ff);
  assert(c.Ready() && c.moving.count == 1);
  for (unsigned i = 0; i < 4; ++i)
    for (unsigned j = 0; j < 4; ++j)
      assert(c.LightValid(i) &&
             fixed.lightPosition[i][j] == u.lightPosition[i][j]);
  c.FrameReset();
  assert(!c.moving.count && !c.batch.shelter.origin[0] && !c.Ready());
  std::puts("PASS actor packets, interpolation, masks, cap, room reset, "
            "independent native and rain light slots");
  std::puts("PASS environment packet, dry pass, water and ice mask, courtyard, "
            "rain, room reset and native precedence");
}
