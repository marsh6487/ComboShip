// Record the exact production frame-piece command sequence, including mirror
// sampling and the 2Ship-native offset/alpha cap, without a ROM.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
  int type, x, y, right, bottom, s, r, g, b, a, mirror, mask, tw, th;
  const void *texture;
} Gfx;
static int r, g, b, a;
static void sync(Gfx *d) { d->type = 0; }
static void color(Gfx *d, int red, int green, int blue, int alpha) {
  r = red;
  g = green;
  b = blue;
  a = alpha;
  d->type = 0;
}
static void load(Gfx *d, const void *t, int tw, int th, int mirror, int mask) {
  *d = (Gfx){.type = 1,
             .texture = t,
             .tw = tw,
             .th = th,
             .mirror = mirror,
             .mask = mask};
}
static void rect(Gfx *d, int x, int y, int right, int bottom, int s) {
  *d = (Gfx){.type = 2,
             .x = x,
             .y = y,
             .right = right,
             .bottom = bottom,
             .s = s,
             .r = r,
             .g = g,
             .b = b,
             .a = a};
}
#define G_TX_NOMIRROR 0
#define G_TX_MIRROR 1
#define G_TX_WRAP 2
#define G_TX_NOMASK 0
#define gDPPipeSync(d) sync(d)
#define gDPSetPrimColor(d, m, l, r, g, b, a) color(d, r, g, b, a)
#define gDPLoadTextureBlock(d, t, fmt, siz, w, h, p, cs, ct, ms, mt, ss, st)   \
  load(d, t, w, h, cs, ms)
#define gSPWideTextureRectangle(d, x, y, r, b, tile, s, t, dx, dy)             \
  rect(d, x, y, r, b, s)
#include "combo/hud/MagicMeterFrameShadow.h"

static void check(int x, int y, int width, bool mirror, int alpha) {
  Gfx commands[10] = {0};
  Gfx *cursor = commands;
  const char texture[] = "texture";
  MagicMeterFrameShadow_DrawPiece(&cursor, texture, 8, 16, x, y, width, 16,
                                  mirror, 180, 220, 200, alpha);
  if (!alpha || !width) {
    assert(cursor == commands);
    return;
  }
  assert(cursor == commands + 7);
  assert(commands[2].type == 1 && commands[2].texture == texture);
  assert(commands[2].tw == 8 && commands[2].th == 16);
  assert(commands[2].mirror ==
         ((mirror ? G_TX_MIRROR : G_TX_NOMIRROR) | G_TX_WRAP));
  assert(commands[2].mask == (mirror ? 3 : 0));
  Gfx shadow = commands[3], foreground = commands[6];
  assert(shadow.type == 2 && foreground.type == 2);
  assert(shadow.r == 0 && shadow.g == 0 && shadow.b == 0 &&
         shadow.a == (alpha > 100 ? 100 : alpha));
  assert(shadow.x == foreground.x + 8 && shadow.y == foreground.y + 8);
  assert(shadow.right == foreground.right + 8 &&
         shadow.bottom == foreground.bottom + 8);
  assert(foreground.x == x * 4 && foreground.y == y * 4 &&
         foreground.right == (x + width) * 4 &&
         foreground.bottom == (y + 16) * 4);
  assert(shadow.s == (mirror ? 256 : 0) && foreground.s == shadow.s);
  assert(foreground.r == 180 && foreground.g == 220 && foreground.b == 200 &&
         foreground.a == alpha);
}

int main(void) {
  for (int alpha = 0; alpha <= 255; ++alpha) {
    check(-59, 34, 8, false, alpha);
    check(26, 34, 48, false, alpha);
    check(26, 34, 148, false, alpha);
    check(174, 42, 8, true, alpha);
    check(26, 34, 0, false, alpha);
  }
  puts("OoT texture-shaped frame shadow: native 2Ship offset, mirrored cap, "
       "alpha and untouched fill bounds passed.");
  return 0;
}
