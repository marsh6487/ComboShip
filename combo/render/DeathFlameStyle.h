#pragma once

#include <math.h>
#include <stdint.h>

enum { DEATH_FLAME_WIDTH = 128, DEATH_FLAME_HEIGHT = 256, DEATH_FLAME_FRAMES = 12 };

typedef struct {
    uint8_t heat;
    uint8_t opacity;
} DeathFlameTexel;

_Static_assert(sizeof(DeathFlameTexel) == 2, "Death flame texels must match IA16 byte order");

static inline float DeathFlame_Clamp(float value, float low, float high) {
    if (value < low)
        return low;
    return value > high ? high : value;
}

static inline float DeathFlame_Smooth(float t) {
    t = DeathFlame_Clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

static inline float DeathFlame_Phase(int life, int duration) {
    return duration > 0 ? DeathFlame_Clamp(1.f - (float)life / duration, 0.f, 1.f) : 1.f;
}

static inline float DeathFlame_Hash(int x, int y) {
    uint32_t value = (uint32_t)x * 0x045D9F3Bu ^ (uint32_t)y * 0x119DE1F3u;
    value = (value ^ (value >> 16)) * 0x045D9F3Bu;
    return ((value ^ (value >> 16)) & 0xFFFFu) * (1.f / 65535.f);
}

static inline float DeathFlame_Mix(float a, float b, float t) {
    return a + (b - a) * t;
}

static inline float DeathFlame_Flow(float x, float y) {
    // Each noise layer is offset into the positive quadrant.
    const int ix = (int)x;
    const int iy = (int)y;
    const float fx = x - ix;
    const float fy = y - iy;
    const float u = fx * fx * (3.f - 2.f * fx);
    const float v = fy * fy * (3.f - 2.f * fy);
    const float first = DeathFlame_Mix(DeathFlame_Hash(ix, iy), DeathFlame_Hash(ix + 1, iy), u);
    const float next = DeathFlame_Mix(DeathFlame_Hash(ix, iy + 1), DeathFlame_Hash(ix + 1, iy + 1), u);
    return DeathFlame_Mix(first, next, v);
}

static inline uint8_t DeathFlame_Byte(float value) {
    return (uint8_t)(DeathFlame_Clamp(value, 0.f, 255.f) + 0.5f);
}

static inline int DeathFlame_StampIndex(float age) {
    return (int)(age * (DEATH_FLAME_FRAMES - 1) + 0.5f);
}

static inline void DeathFlame_Shape(DeathFlameTexel stamp[DEATH_FLAME_HEIGHT][DEATH_FLAME_WIDTH], int frame) {
    static const struct {
        float origin, spread, ignition, speed, lean;
    } ribbons[] = {
        { -.21f, .29f, -.16f, 1.48f, -.24f },
        { .06f, .40f, -.10f, 1.67f, .15f },
        { .23f, .24f, -.05f, 1.24f, .34f },
        { -.13f, .33f, .055f, 1.54f, -.16f },
        { .16f, .30f, .21f, 1.64f, .26f },
        { -.20f, .245f, .24f, 1.87f, -.22f },
        { -.04f, .41f, .39f, 1.68f, -.16f },
        { .25f, .22f, .52f, 1.51f, .13f },
        { -.19f, .25f, .60f, 1.55f, -.14f },
    };
    enum { RIBBON_COUNT = sizeof(ribbons) / sizeof(*ribbons) };
    const float age = (float)frame / (DEATH_FLAME_FRAMES - 1);

    // Stagger the rising fronts. Their trailing edge lifts and fades as the fuel burns out.
    struct {
        float origin, lean, offset, width, tail, tip, inverseHeight, fadeIn, energy, breakup;
    } active[RIBBON_COUNT];
    int activeCount = 0;
    for (int i = 0; i < RIBBON_COUNT; ++i) {
        const float time = age - ribbons[i].ignition;
        if (time <= 0.f || time >= .67f)
            continue;

        const float spent = DeathFlame_Smooth((time - .24f) / .43f);
        const float tail = .018f + .49f * DeathFlame_Smooth((time - .17f) / .54f);
        const float tip = fminf(.95f, .22f + ribbons[i].speed * time);
        active[activeCount].origin = ribbons[i].origin;
        active[activeCount].lean = ribbons[i].lean;
        active[activeCount].offset = ribbons[i].lean * .27f * time;
        active[activeCount].width = ribbons[i].spread * (1.f - .48f * spent);
        active[activeCount].tail = tail;
        active[activeCount].tip = tip;
        active[activeCount].inverseHeight = 1.f / (tip - tail);
        active[activeCount].fadeIn = 1.f / (.054f + .155f * spent);
        active[activeCount].energy = DeathFlame_Smooth(time * 9.4f) * (1.f - spent);
        active[activeCount].breakup = DeathFlame_Smooth((time - .19f) * 5.2f);
        ++activeCount;
    }

    for (int row = 0; row < DEATH_FLAME_HEIGHT; ++row) {
        const float y = 1.f - (row + 0.5f) / DEATH_FLAME_HEIGHT;
        // Both the contour and the heat detail travel upward through the same flow.
        const float lift = y - 1.26f * age;
        const float cooling = 1.f - .65f * DeathFlame_Smooth((y - .26f) * 1.30f);
        struct {
            float origin, center, width, warp, fray, tipFade, tail, fadeIn, energy, breakup, wispThreshold;
        } slices[RIBBON_COUNT];
        int count = 0;
        float left = 1.f;
        float right = -1.f;
        for (int i = 0; i < activeCount; ++i) {
            if (y <= active[i].tail || y >= active[i].tip)
                continue;

            const float height = fminf(1.f, (y - active[i].tail) * active[i].inverseHeight);
            const float center = active[i].origin + active[i].lean * (.12f + .74f * height) * height +
                                 active[i].offset;
            const float width = active[i].width * powf(1.f - height, .60f);
            const float warp = .11f + .27f * height;
            const float fray = .14f * height;
            const float reach = 1.19f * width + .5f * (warp + fray) + .019f;
            left = fminf(left, center - reach);
            right = fmaxf(right, center + reach);
            slices[count].origin = active[i].origin;
            slices[count].center = center;
            slices[count].width = width;
            slices[count].warp = warp;
            slices[count].fray = fray;
            slices[count].tipFade = DeathFlame_Smooth((1.f - height) * 20.f);
            slices[count].tail = active[i].tail;
            slices[count].fadeIn = active[i].fadeIn;
            slices[count].energy = active[i].energy;
            slices[count].breakup = active[i].breakup * DeathFlame_Smooth((height - .19f) * 2.8f);
            slices[count].wispThreshold = .22f + .34f * height;
            ++count;
        }

        for (int column = 0; column < DEATH_FLAME_WIDTH; ++column) {
            const float x = (column + 0.5f) * (2.f / DEATH_FLAME_WIDTH) - 1.f;
            if (x < left || x > right || fabsf(x) >= .97f) {
                stamp[row][column] = (DeathFlameTexel){ 0, 0 };
                continue;
            }

            const float roll = DeathFlame_Flow(8.6f + 4.4f * x, 16.3f + 8.f * lift) - .5f;
            const float rib = DeathFlame_Flow(16.2f + 10.6f * x + .85f * roll, 20.3f + 8.4f * lift) - .5f;
            const float grain = DeathFlame_Flow(31.6f + 19.3f * x + 1.12f * rib, 26.1f + 16.5f * lift);
            const float folds = .67f * (rib + .5f) + .33f * grain;
            const float patchHeat = (.59f + .41f * DeathFlame_Smooth((folds - .25f) * 2.5f)) * cooling;
            const float rim = DeathFlame_Smooth((.97f - fabsf(x)) * 18.f);
            float heat = 0.f;
            float opacity = 0.f;
            for (int i = 0; i < count; ++i) {
                const float width = slices[i].width * (1.f + .38f * rib);
                const float center = slices[i].center + slices[i].warp * roll + slices[i].fray * rib;
                const float distance = width - fabsf(x - center);
                const float edge = DeathFlame_Smooth((distance + .019f) / .076f);
                const float dx = x - slices[i].origin;
                const float tail = DeathFlame_Smooth((y - slices[i].tail - .28f * dx * dx) * slices[i].fadeIn);
                const float density = edge * tail * slices[i].tipFade * slices[i].energy * rim;
                const float wisps = DeathFlame_Smooth((folds - slices[i].wispThreshold) * 7.1f);
                const float coverage = density * DeathFlame_Mix(1.f, wisps, slices[i].breakup);
                const float coreWidth = width * .97f;
                const float core = DeathFlame_Smooth((distance + .022f) / (coreWidth < .12f ? .12f : coreWidth));
                const float temperature = (.37f + .63f * core) * patchHeat * density;
                opacity = opacity > coverage ? opacity : coverage;
                heat = heat > temperature ? heat : temperature;
            }
            stamp[row][column] = (DeathFlameTexel){ DeathFlame_Byte(255.f * heat), DeathFlame_Byte(255.f * opacity) };
        }
    }
}

static inline float DeathFlame_Opacity(float age) {
    return (0.69f + 0.31f * DeathFlame_Smooth(age * 8.f)) * (1.f - DeathFlame_Smooth((age - 0.12f) / 0.88f));
}
