#include "combo/render/FieldSkyHost.h"
#include "fast/FieldSky.h"
#include <cassert>

int main() {
  using namespace Fast;
  auto atlas = FieldSky::Atlas();
  assert(atlas && atlas == FieldSky::Atlas() && atlas->size == 1024);
  assert(atlas->rg.size() == 2u * 1024u * 1024u);
  auto sample = [&](unsigned x, unsigned y) {
    return atlas->rg[2u * (1024u * y + x)];
  };
  for (unsigned n = 1; n <= 128; ++n) {
    assert(sample(0, 640 + n) == sample(128, 640 + n));
    assert(sample(129, 640 + n) == sample(1, 640 + n));
    assert(sample(n, 640) == sample(n, 768));
    assert(sample(n, 769) == sample(n, 641));
  }
  const auto flags = FieldSkyHost_Flags(300, 3, 1, 40);
  assert(flags == 65535u);
  assert(FieldSkyHost_Flags(0, unsigned(-1), 0, 0) == 0u);
  assert(FieldSkyHost_Weather(0, 30, 255) == 255);
  assert(FieldSkyHost_Weather(15, 30, 32) == 127);
  assert(FieldSkyHost_Weather(3, 60, 180) == 180);
  assert(FieldSkyHost_Weather(80, 60, 0) == 255);
  assert(FieldSkyHost_OotOvercast(0, 1, 3, 80) == 80);
  assert(FieldSkyHost_OotOvercast(1, 0, 3, 80) == 175);
  assert(FieldSkyHost_OotOvercast(1, 1, 0, 16) == 255);
  assert(FieldSkyHost_OotOvercast(0, 1, 2, 255) == 0);
  FieldSkyHostWeatherState weather{};
  assert(FieldSkyHost_SmoothWeather(&weather, 100, 200) == 200);
  assert(FieldSkyHost_SmoothWeather(&weather, 101, 0) == 196);
  assert(FieldSkyHost_SmoothWeather(&weather, 101, 255) == 196);
  assert(FieldSkyHost_SmoothWeather(&weather, 111, 255) == 236);
  assert(FieldSkyHost_SmoothWeather(&weather, 116, 255) == 255);
  assert(FieldSkyHost_SmoothWeather(&weather, 300, 0) == 0);
  assert(FieldSkyHost_SmoothWeather(&weather, 301, 255) == 4);
  FieldSky::MoonFallback moon;
  assert(!moon.Consume());
  moon.Record(false, false);
  assert(!moon.Consume());
  moon.Record(true, true);
  assert(!moon.Consume()); // MM cannot suppress the native moon.
  moon.Record(false, true);
  assert(moon.Consume() && !moon.Consume());
  moon.Record(false, true);
  moon.Record(false, false);
  assert(!moon.Consume()); // a later failure cannot inherit success.
  moon.Record(true, true);
  assert(!moon.Consume() && moon.ConsumeFilter() && moon.ConsumeStars());
  assert(!moon.ConsumeFilter() && !moon.ConsumeStars());
  moon.Record(false, true);
  assert(moon.Consume() && moon.ConsumeFilter() && !moon.ConsumeStars());
  moon.Record(true, true, false, false);
  assert(!moon.Consume() && !moon.ConsumeFilter() && !moon.ConsumeStars());
  moon.Record(true, true);
  moon.Record(false, false);
  assert(!moon.Consume() && !moon.ConsumeFilter() && !moon.ConsumeStars());
  FieldWater::Batch beforeWrap, afterWrap;
  FieldSky::Build(beforeWrap, 0, 143999, 32768, 0xffffff, false, false);
  FieldSky::Build(afterWrap, 0, 144000, 32768, 0xffffff, false, false);
  assert(afterWrap.params.eyeTime[3] > beforeWrap.params.eyeTime[3]);
  assert(afterWrap.params.eyeTime[3] - beforeWrap.params.eyeTime[3] < .06f);
  for (bool dx : {false, true}) {
    FieldWater::Batch batch;
    FieldSky::Build(batch, flags, 20, 32768, 0xff80aa, false, dx, 27, 81);
    assert(batch.vertices.size() == 6 && batch.lightMode &&
           batch.iceLayers == atlas);
    assert(batch.params.eyeTime[3] == 1.f &&
           batch.params.lightPosition[0][0] == .5f);
    assert(batch.params.wetness[0] == 1.f && batch.params.wetness[1] == 3.f &&
           batch.params.wetness[3] == 1.f);
    assert(batch.params.lightColor[0][0] == 1.f &&
           batch.params.lightColor[0][1] == 128.f / 255.f);
    assert(batch.vertices.front().clip[2] == (dx ? 0.f : -1.f));
    assert(batch.params.lightPosition[0][2] == .27f);
    assert(batch.params.lightPosition[0][3] == .81f);
    assert(batch.params.lightColor[0][3] == 0.f);
    FieldWater::Batch market;
    FieldSky::Build(market, FieldSkyHost_Flags(0, 1, 0, 0), 20, 32768,
                    FIELD_SKY_MARKET_BACKGROUND | 0xff80aa, false, dx);
    assert(market.params.lightColor[0][3] == 1.f);
    assert(market.params.lightColor[0][0] == 1.f &&
           market.params.lightColor[0][1] == 128.f / 255.f);
    assert(market.params.lightColor[0][2] == 170.f / 255.f);
    assert(FieldSky::Gain(-20) == 0.f && FieldSky::Gain(160) == 1.f);
  }
}
