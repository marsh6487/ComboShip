// Exercise the production notch geometry and display-list command writer.
// Display-list macros are recorded; this is not a native renderer capture.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
  int type, x, y, right, bottom, alpha;
} Gfx;
static int currentAlpha;

static void command(Gfx *d) { d->type = 0; }
static void color(Gfx *d, int a) {
  currentAlpha = a;
  d->type = 0;
}
static void rect(Gfx *d, int type, int x, int y, int r, int b) {
  *d = (Gfx){type, x, y, r, b, currentAlpha};
}
#define gDPPipeSync(d) command(d)
#define gDPSetCombineMode(d, ...) command(d)
#define gDPSetCombineLERP(d, ...) command(d)
#define gDPSetPrimColor(d, m, l, r, g, b, a) color(d, a)
#define gDPFillRectangle(d, x, y, r, b) rect(d, 1, x, y, r, b)
#define gDPFillWideRectangle(d, x, y, r, b) rect(d, 2, x, y, r, b)
#include "combo/hud/MagicMeterNotchesDraw.h"

static int draw(int capacity, float scale, bool cape, bool wide, int alpha) {
  Gfx commands[256] = {0};
  Gfx *cursor = commands;
  const int16_t unscaledWidth = MagicMeter_BarWidth(capacity);
  const int height = (int)(7 * scale);
  const int baseX = wide ? -59 : 26;
  const int baseY = 37;
  const int basic = MAGIC_METER_COST_BASIC / (cape ? 2 : 1);
  const int standard = MAGIC_METER_COST_STANDARD / (cape ? 2 : 1);
  const int heavy = MAGIC_METER_COST_HEAVY / (cape ? 2 : 1);
  MagicMeterNotches_Draw(&cursor, capacity, unscaledWidth, baseX, baseY, height,
                         scale, wide, alpha, basic, standard, heavy);
  assert(cursor >= commands && cursor <= commands + 256);
  const int width = (int)(unscaledWidth * scale);
  const int step =
      MagicMeterNotches_Step(capacity, width, basic, standard, heavy);

  int count = 0, offsets[MAGIC_METER_NOTCH_MAX_COUNT],
      heights[MAGIC_METER_NOTCH_MAX_COUNT], n = 0, last = 0;
  if (alpha > 0 && height > 0 && step > 0) {
    for (int units = step; units < capacity; units += step) {
      const int off =
          (int)(MagicMeter_FillWidth(capacity, unscaledWidth, units) * scale);
      if (off - last < 2 || width - off < 1) {
        continue;
      }
      assert(n < MAGIC_METER_NOTCH_MAX_COUNT);
      last = off;
      offsets[n] = off;
      heights[n++] = MagicMeterNotches_Height(
          height, MagicMeterNotches_Kind(units, standard, heavy));
    }
  }
  for (Gfx *d = commands; d < cursor; ++d) {
    if (d->type == 0) {
      continue;
    }
    assert(n > 0 && count < 2 * n);
    assert(d->type == (wide ? 2 : 1));
    assert(d->x == baseX + offsets[count % n] && d->right == d->x + 1);
    assert(d->y == baseY &&
           d->bottom == baseY + (count < n ? heights[count] : 1));
    assert(d->alpha == alpha * 3 / 4);
    assert(d->x > baseX && d->right <= baseX + width);
    ++count;
  }
  assert(count == 2 * n);
  return n;
}

int main(void) {
  assert(MagicMeterNotches_Step(48, 48, 4, 12, 24) == 4);
  assert(MagicMeterNotches_Step(48, 48, 2, 6, 12) == 6);
  assert(MagicMeterNotches_Step(96, 96, 2, 6, 12) == 6);
  assert(MagicMeterNotches_Kind(4, 12, 24) == MAGIC_METER_NOTCH_BASIC);
  assert(MagicMeterNotches_Kind(12, 12, 24) == MAGIC_METER_NOTCH_STANDARD);
  assert(MagicMeterNotches_Kind(24, 12, 24) == MAGIC_METER_NOTCH_HEAVY);
  assert(MagicMeterNotches_Kind(6, 6, 12) == MAGIC_METER_NOTCH_STANDARD);
  assert(MagicMeterNotches_Kind(12, 6, 12) == MAGIC_METER_NOTCH_HEAVY);
  assert(draw(48, 1.0f, false, false, 255) == 11);
  assert(draw(48, 1.0f, true, true, 255) == 7);
  assert(draw(100, 1.0f, false, true, 255) == 24);
  assert(draw(100, 1.0f, true, false, 255) == 16);
  assert(draw(194, 1.0f, true, true, 0) == 0);
  assert(draw(0, 1.0f, false, false, 255) == 0);
  assert(draw(3, 0.25f, false, true, 255) == 0);
  for (int capacity = 1; capacity <= INT16_MAX; capacity += 17) {
    const float scales[] = {0.25f, 0.75f, 1.0f, 1.35f, 4.0f};
    for (size_t i = 0; i < sizeof(scales) / sizeof(scales[0]); ++i) {
      draw(capacity, scales[i], false, false, 173);
      draw(capacity, scales[i], true, true, 255);
    }
  }
  puts("Magic notch geometry and command emission pass (both coordinate "
       "spaces, cape, scaled HUD, large capacity).");
  return 0;
}
