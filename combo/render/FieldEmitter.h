#pragma once
// Included by native draw code after global.h. A moving light has no ownership
// of game lights, collision or action state. Submit only at an actual draw.
#include "fast/FieldSurfaceMaterial.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <stdint.h>

enum {
    FIELD_FLAME = 0xFF5012,
    FIELD_FROST = 0x39C7FF,
    FIELD_RADIANCE = 0xFFE584,
    FIELD_SHADE = 0xA049FF,
    FIELD_SOUL = 0xD58DFF,
    FIELD_WIND = 0x50FFBC,
    FIELD_CRIMSON = 0xFF173F,
    FIELD_AQUA = 0x16BFFF
};

static inline int FieldEmitter_Valid(Vec3f p) {
    // Reject NaNs, infinities and out-of-range scene coordinates before narrowing.
    return p.x >= -32768.f && p.x <= 32767.f && p.y >= -32768.f && p.y <= 32767.f && p.z >= -32768.f && p.z <= 32767.f;
}
static inline uint32_t FieldEmitter_YZ(Vec3f p) {
    return ((uint32_t)(uint16_t)(int16_t)p.y << 16) | (uint16_t)(int16_t)p.z;
}
static inline void FieldEmitter_Write(PlayState* play, uint16_t source, Vec3f p, const Vec3f* previous, uint32_t color,
                                      unsigned radius, float gain) {
    if (!play || !play->state.gfxCtx || !FieldEmitter_Valid(p) || !(gain > 0.f) || !color || !radius || radius > 600 ||
        !CVarGetInteger(FIELD_ENV_CVAR("Enabled"), 0))
        return;
    GraphicsContext* gfx = play->state.gfxCtx;
    Gfx** cursor = &gfx->polyOpa.p;
    const uintptr_t head = (uintptr_t)*cursor, end = (uintptr_t)gfx->polyOpa.d;
    if (!head || end <= head || end - head < 67 * sizeof(Gfx))
        return;
    // Interpolate only continuous motion. The optional sample belongs to the
    // current draw, so object reuse and a room change cannot join old trails.
    if (previous && FieldEmitter_Valid(*previous)) {
        const float dx = previous->x - p.x, dy = previous->y - p.y, dz = previous->z - p.z;
        const float delta = dx * dx + dy * dy + dz * dz;
        if (delta >= 1.f && delta < 256.f * 256.f) {
            gSPFieldGrass((*cursor)++, FIELD_EMITTER_FROM, (uint16_t)(int16_t)previous->x, FieldEmitter_YZ(*previous));
        }
    }
    const uint32_t alpha = gain >= 1.f ? 255u : (uint32_t)(gain * 255.f + .5f);
    gSPFieldGrass((*cursor)++, FIELD_EMITTER_POSITION, (uint16_t)(int16_t)p.x, FieldEmitter_YZ(p));
    gSPFieldGrass((*cursor)++, FIELD_EMITTER_COLOR, source | radius, (color << 8) | alpha);
}

static inline void FieldEmitter_Actor(PlayState* play, const Actor* actor, uint16_t source, uint32_t color,
                                      unsigned radius, float gain) {
    FieldEmitter_Write(play, source, actor->world.pos, &actor->prevPos, color, radius, gain);
}

static inline void FieldEmitter_Arrow(PlayState* play, const Actor* actor, int element) {
    // Both games order their elemental arrow and seed variants identically.
    static const uint32_t palette[] = { FIELD_FLAME, FIELD_FROST, FIELD_RADIANCE, FIELD_SHADE, FIELD_SOUL, FIELD_WIND };
    if ((unsigned)element < sizeof(palette) / sizeof(palette[0])) {
        FieldEmitter_Actor(play, actor, element == 0 ? FIELD_EMITTER_FIRE : FIELD_EMITTER_MAGIC, palette[element],
                           element == 0 ? 235 : 195, 1.f);
    }
}
static inline uint32_t FieldEmitter_FairyChannel(float channel) {
    // Retain some light from the pale core, even for saturated targeting colors.
    return channel >= 255.f ? 255u : channel > 0.f ? (uint32_t)(38.f + .85f * channel) : 38u;
}
static inline void FieldEmitter_Fairy(PlayState* play, const Actor* actor, float r, float g, float b, float alpha) {
    if (!(actor->scale.y > 0.f && alpha > 0.f))
        return;
    const uint32_t rgb =
        (FieldEmitter_FairyChannel(r) << 16) | (FieldEmitter_FairyChannel(g) << 8) | FieldEmitter_FairyChannel(b);
    const float size = actor->scale.y * 125.f;
    FieldEmitter_Actor(play, actor, FIELD_EMITTER_FAIRY, rgb, 122, .72f * (size < 1.f ? size : 1.f) * (alpha / 255.f));
}
