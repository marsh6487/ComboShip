#ifndef COMBO_HYDROMANCER_LIQUID_H
#define COMBO_HYDROMANCER_LIQUID_H

/* R2 moving water surfaces, in fractions of player height. Generate only
 * unique vertices, with a second copy of the seam on the two wide rings.
 * The fragment study's specular lobes, rim, ripple and foam are evaluated
 * at the animated mesh vertices for native G_CC_SHADE. */
#include <math.h>
#define HYDRO_TAU 6.28318530718f
#define HYDRO_ARC 48
#define HYDRO_PRECISION 8192.f

enum { HYDRO_FX_LEFT, HYDRO_FX_RIGHT, HYDRO_FX_BOLT, HYDRO_FX_JET, HYDRO_FX_BARRIER, HYDRO_FX_WAVE, HYDRO_FX_FEED };
typedef struct {
    int arcs, rows, drops;
} HydroTopology;
static const HydroTopology sHydroTopology[] = { { 16, 10, 9 },  { 16, 10, 9 }, { 12, 13, 10 }, { 14, 32, 30 },
                                                { 48, 10, 16 }, { 48, 6, 23 }, { 8, 9, 0 } };
typedef struct {
    Vec3f p, n;
    float alpha;
} HydroPoint;
typedef struct {
    Vec3f x, y, z;
} HydroAxes;
static Vec3f HydroV(float x, float y, float z) {
    Vec3f v = { x, y, z };
    return v;
}
static Vec3f HydroAdd(Vec3f a, Vec3f b, float scale) {
    return HydroV(a.x + scale * b.x, a.y + scale * b.y, a.z + scale * b.z);
}
static float HydroDot(Vec3f a, Vec3f b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
static Vec3f HydroSub(Vec3f a, Vec3f b) {
    return HydroV(a.x - b.x, a.y - b.y, a.z - b.z);
}
static Vec3f HydroUnit(Vec3f a) {
    float i = 1.0f / sqrtf(fmaxf(1e-20f, a.x * a.x + a.y * a.y + a.z * a.z));
    return HydroV(i * a.x, i * a.y, i * a.z);
}
static Vec3f HydroCross(Vec3f a, Vec3f b) {
    return HydroV(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static float HydroSq(float f) {
    return f * f;
}
static float HydroPeak(float f) {
    float x = fmaxf(0.f, f);
    return HydroSq(HydroSq(x));
}
/* A rotating surface with independent travelling ripples. Cuff and fingertips
 * feather into the character so a solid boundary never cuts across the hand. */
static HydroPoint HydroSurface(int mode, float u, float a, float t) {
    HydroPoint v;
    float r, z, x = 0.f, y = 0.f, alpha, theta = a, squash = 1.f;
    if (mode <= 1) {
        float side = mode ? -1.f : 1.f;
        float phase = 3.9f * t + mode * 2.71f;
        float b = side * a;
        float chop = sinf(3 * b - phase) + .46f * sinf(5 * b + 1.7f * phase) + .18f * sinf(7 * b - 2 * phase);
        float crest = HydroPeak(sinf(4 * b - phase * 1.3f + .86f * sinf(3 * b + phase)));
        float roll = HydroPeak(sinf(2 * b + 10 * u - phase * 1.27f));
        float curl = HydroPeak(sinf(3 * b - 15 * u + phase * 1.53f));
        float lip = HydroSq(HydroSq(u));
        float skin = .032f - .010f * HydroSq(sinf(3.14159f * u)) - .021f * HydroSq(HydroSq(1 - u));
        float knuckle = .003f * sinf(6.28318f * u);
        z = -.044f + .115f * u + (.009f * chop + .018f * crest) * lip + .0028f * sinf(3 * b + 5 * u - phase);
        r = skin + knuckle + .004f * roll + .003f * curl + .0028f * sinf(3 * b - 5 * u + phase) +
            lip * (.006f * chop + .006f * crest) + .0017f * sinf(5 * b + 10 * u - phase);
        squash = .81f + .15f * u;
        alpha = .36f + .22f * roll + .13f * curl + .1f * chop + .27f * lip;
        if (u < .17f)
            alpha *= u * 5.8f;
        if (u > .99f)
            alpha = .52f + .32f * crest;
    } else if (mode == 2 || mode == 3) {
        float wave = t * 13;
        float envelope = fmaxf(0, sinf(.5f * HYDRO_TAU * u));
        if (mode == 2) {
            z = -.19f + .29f * u;
            r = .001f + .051f * envelope * (.34f + .83f * u);
            x = .009f * sinf(u * 8 - wave * .45f) * envelope;
            y = .005f * sinf(u * 9 + wave * .62f) * envelope;
            alpha = .16f + .53f * envelope + .15f * u;
        } else {
            z = u;
            r = (.022f + .031f * sqrtf(envelope)) * fminf(1, .63f + (1 - u) * 8);
            x = .026f * envelope * sinf(12 * u - wave * .65f);
            y = .020f * envelope * sinf(19 * u - wave * .92f);
            alpha = .51f + .07f * envelope;
        }
        float phase = u * (mode == 2 ? 13 : 24) - wave;
        float roll = sinf(3 * a - phase);
        r *= 1 + .18f * roll + .11f * sinf(5 * a + 1.37f * phase) + .09f * sinf(a * 2 - 1.13f * phase);
        alpha += .13f * roll + .09f * sinf(5 * a + phase * 1.53f);
    } else {
        float w = 5 * t;
        float chop = sinf(4 * a - w) + .52f * sinf(8 * a + w * 2) + .27f * sinf(13 * a - w * 3);
        if (mode == 4) {
            float lip = HydroPeak((u - .60f) * 2.5f);
            theta = a + .22f * u + .036f * u * sinf(5 * a + 7 * u - w);
            z = .168f + .016f * sinf(4 * a + w) + u * (.406f + .060f * chop + .041f * sinf(a - w * .4f));
            r = .352f + .044f * u + .057f * lip + .029f * sinf(4 * a + 11 * u - w) +
                .015f * sinf(8 * a - 7 * u - w * 2) * u;
            alpha = .29f + .081f * sinf(5 * a + 9 * u - w) + .38f * lip + .08f * u;
        } else {
            r = .48f + .23f * u + .041f * sinf(7 * a + w) + .024f * sinf(13 * a - w) * u;
            z = .026f * u + .105f * u * u * (.57f + .43f * sinf(a * 9 + w)) + .017f * chop;
            alpha = .27f + .48f * u * u + .057f * chop;
        }
        if (u < .1f)
            alpha *= u * 10;
    }
    v.p = HydroV(x + cosf(theta) * r, y + sinf(theta) * r * squash, z);
    if (mode <= 1) {
        v.p.x *= 1.04f;
        v.p.y *= 1.28f;
        v.p.z -= .032f;
    }
    v.n = HydroV(0, 0, 1);
    v.alpha = fminf(.9f, fmaxf(0, alpha));
    return v;
}

static HydroAxes HydroBasis(Vec3f axis, Vec3f up) {
    HydroAxes axes;
    axes.z = HydroUnit(axis);
    Vec3f x = HydroCross(up, axes.z);
    if (HydroDot(x, x) < .0001f)
        x = HydroCross(fabsf(axes.z.y) < .97f ? HydroV(0, 1, 0) : HydroV(0, 0, 1), axes.z);
    axes.x = HydroUnit(x);
    axes.y = HydroCross(axes.z, axes.x);
    return axes;
}
static Vec3f HydroViewVector(HydroAxes view, Vec3f v) {
    return HydroV(HydroDot(view.x, v), HydroDot(view.y, v), HydroDot(view.z, v));
}
typedef struct {
    HydroAxes normal;
    float time, span;
} HydroLight;
static u8 HydroByte(float f) {
    return (u8)(fminf(1.f, fmaxf(0.f, f)) * 255 + .5f);
}
static Vtx HydroShade(HydroLight* light, HydroPoint v) {
    Vec3f p = v.p;
    Vec3f n = HydroAdd(HydroAdd(HydroAdd(HydroV(0, 0, 0), light->normal.x, v.n.x), light->normal.y, v.n.y),
                       light->normal.z, v.n.z);
    n = HydroUnit(n);
    if (n.z < 0)
        n = HydroV(-n.x, -n.y, -n.z);
    float rim = 1.f - fminf(1.f, n.z);
    float ripple = sinf((p.z * 84 + p.x * 44 + p.y * 37) * light->span - light->time * 8 +
                        2.5f * sinf(p.x * light->span * 58 - light->time * 4));
    float l = fminf(1, fmaxf(0, HydroDot(n, HydroUnit(HydroV(-.38f, .76f, .77f)))));
    float flash = fminf(1, fmaxf(0, HydroDot(n, HydroUnit(HydroV(.57f, .43f, .77f)))));
    float s = HydroPeak(HydroPeak(l)), h = HydroSq(HydroPeak(HydroPeak(flash)));
    float foam = fminf(1, fmaxf(0, (v.alpha + .12f * ripple - .46f) / .32f));
    foam = foam * foam * (3 - 2 * foam);
    float mix = .35f + .5f * l + .15f * ripple;
    float spec = s * .75f + h * .62f + foam * .55f;
    float a = fminf(.94f, v.alpha * (.76f + .34f * rim + (s + h) * .6f));
    Vtx out =
        VTX((s16)roundf(p.x * HYDRO_PRECISION), (s16)roundf(p.y * HYDRO_PRECISION), (s16)roundf(p.z * HYDRO_PRECISION),
            0, 0, HydroByte(.025f + .165f * mix + .25f * rim * rim + .73f * spec),
            HydroByte(.22f + .50f * mix + .38f * rim * rim + .89f * spec),
            HydroByte(.40f + .47f * mix + .43f * rim * rim + spec), HydroByte(a));
    return out;
}
static int HydroStride(HydroTopology top) {
    return top.arcs + (top.arcs > 16);
}
static int HydroVertexCount(HydroTopology top) {
    return HydroStride(top) * (top.rows + 1) + top.drops * 7;
}
static int HydroCommandCount(HydroTopology top) {
    // One paired load for a narrow ring, or four sectors of two loads for a 48-sided ring.
    return top.rows * (top.arcs + (top.arcs > 16 ? 8 : 1)) + top.drops * 6 + 1;
}
static void HydroShell(Vtx* v, HydroLight* light, int mode, HydroTopology top) {
    int around = top.arcs, along = top.rows;
    HydroPoint rows[3][HYDRO_ARC];
    for (int k = 0; k <= along + 1; k++) {
        if (k <= along)
            for (int j = 0; j < around; j++)
                rows[k % 3][j] = HydroSurface(mode, (float)k / along, HYDRO_TAU * j / around, light->time);
        if (!k)
            continue;
        int i = k - 1;
        HydroPoint *row = rows[i % 3], *prev = i ? rows[(i - 1) % 3] : row, *next = k <= along ? rows[k % 3] : row;
        for (int j = 0; j < around; j++) {
            Vec3f du = HydroSub(next[j].p, prev[j].p);
            Vec3f da = HydroSub(row[(j + 1) % around].p, row[(j + around - 1) % around].p);
            row[j].n = HydroUnit(mode == 5 ? HydroCross(du, da) : HydroCross(da, du));
        }

        for (int j = 0; j < around; j++)
            v[j] = HydroShade(light, row[j]);
        if (around > 16)
            v[around] = v[0];
        v += HydroStride(top);
    }
}
static void HydroDroplet(Vtx* out, HydroLight* light, Vec3f p, float radius, float a, float aspect) {
    HydroPoint lo = { p, { 0, 0, -1 }, a * .8f }, hi = { p, { 0, 0, 1 }, a };
    lo.p.z -= aspect * radius;
    hi.p.z += aspect * radius;
    HydroPoint ring[5];
    for (int i = 0; i < 5; i++) {
        float x = cosf(HYDRO_TAU * i / 5), y = sinf(HYDRO_TAU * i / 5);
        ring[i].n = HydroV(x, y, 0);
        ring[i].p = HydroV(p.x + x * radius, p.y + y * radius, p.z);
        ring[i].alpha = a;
    }

    out[0] = HydroShade(light, hi);
    out[1] = HydroShade(light, lo);
    for (int i = 0; i < 5; i++)
        out[i + 2] = HydroShade(light, ring[i]);
}
static void HydroVertices(Vtx* out, HydroLight* light, int effect) {
    HydroTopology top = sHydroTopology[effect];
    int mode = effect == HYDRO_FX_FEED ? HYDRO_FX_JET : effect;
    HydroShell(out, light, mode, top);
    out += HydroStride(top) * (top.rows + 1);
    float seconds = light->time;
    for (int i = 0; i < top.drops; i++) {
        float seed = i * 2.399963f + mode * 1.97f;
        float life = seconds * (1.04f + .31f * sinf(seed)) + .618034f * i + mode * .154f;
        life -= floorf(life);
        float fade = fmaxf(0, sinf(.5f * HYDRO_TAU * life));
        float angle = seed + .73f * life, r, z, rad, aspect;
        if (mode <= 1) {
            angle += seconds * (mode ? -2.7f : 2.7f);
            r = .034f + .014f * life;
            z = (i % 3) ? (.058f + .03f * fade + .015f * sinf(seed)) : (-.018f - .097f * life);
            rad = .0028f + .0016f * (.5f + .5f * sinf(seed));
            aspect = 1.13f + .29f * life;
        } else if (mode <= 3) {
            r = (mode == 2 ? .049f : .058f) + .049f * life;
            z = mode == 2 ? (-.016f - .208f * life) : life;
            rad = .0056f + .0021f * sinf(seed);
            aspect = 2.0f;
        } else {
            r = (mode == 4 ? .444f : .691f) + .09f * life;
            z = (mode == 4 ? .51f : .064f) + .13f * fade + .035f * sinf(seed);
            rad = .0072f + .0034f * sinf(seed);
            aspect = 1.27f;
        }
        HydroDroplet(out + i * 7, light, HydroV(r * cosf(angle), r * sinf(angle), z), rad * sqrtf(fade), .86f * fade,
                     aspect);
    }
}
/* Each pair of rings uses at most 32 resident vertices. Winding follows the
 * outward-facing normals, including the reversed horizontal wave. */
static void HydroCommands(Gfx* dl, Vtx* v, int mode) {
    HydroTopology top = sHydroTopology[mode];
    int stride = HydroStride(top);
    for (int i = 0; i < top.rows; i++, v += stride) {
        int chunks = top.arcs > 16 ? 4 : 1;
        int count = top.arcs / chunks;
        int width = count + (chunks > 1);
        for (int k = 0; k < chunks; k++) {
            if (chunks == 1) {
                gSPVertex(dl++, (uintptr_t)v, width * 2, 0);
            } else {
                gSPVertex(dl++, (uintptr_t)(v + k * count), width, 0);
                gSPVertex(dl++, (uintptr_t)(v + stride + k * count), width, width);
            }
            for (int j = 0; j < count; j++) {
                int b = (j + 1) % width;
                if (mode == HYDRO_FX_WAVE) {
                    gSP2Triangles(dl++, j, width + j, b, 0, width + j, width + b, b, 0);
                } else {
                    gSP2Triangles(dl++, j, b, width + j, 0, width + j, b, width + b, 0);
                }
            }
        }
    }
    v += stride;
    for (int i = 0; i < top.drops; i++, v += 7) {
        gSPVertex(dl++, (uintptr_t)v, 7, 0);
        for (int j = 0; j < 5; j++) {
            int b = 2 + (j + 1) % 5;
            gSP2Triangles(dl++, 0, 2 + j, b, 0, 1, b, 2 + j, 0);
        }
    }
    gSPEndDisplayList(dl);
}
#undef HYDRO_ARC
#undef HYDRO_TAU
#endif
