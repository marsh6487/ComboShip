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
  for (bool dx : {false, true}) {
    FieldWater::Batch batch;
    FieldSky::Build(batch, flags, 20, 32768, 0xff80aa, dx, dx);
    assert(batch.vertices.size() == 6 && batch.lightMode &&
           batch.iceLayers == atlas);
    assert(batch.params.eyeTime[3] == 1.f &&
           batch.params.lightPosition[0][0] == .5f);
    assert(batch.params.wetness[0] == 1.f && batch.params.wetness[1] == 3.f &&
           batch.params.wetness[3] == 1.f);
    assert(batch.params.lightColor[0][0] == 1.f &&
           batch.params.lightColor[0][1] == 128.f / 255.f);
    assert(batch.vertices.front().clip[2] == (dx ? 0.f : -1.f));
  }
}
