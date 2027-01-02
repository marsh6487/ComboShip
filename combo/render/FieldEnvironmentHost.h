#pragma once

#include "fast/FieldSurfaceMaterial.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <stdbool.h>
#include <stdint.h>

// The existing room capture and logic clock are shared. Mist and lighting
// eligibility remain separate so enabling either one cannot turn on the other.
enum {
    FIELD_CAPTURE_MIST = 1,
    FIELD_CAPTURE_ENVIRONMENT = 2,
    FIELD_CAPTURE_ACTORS = 4,
    FIELD_ENV_WITHOUT_MIST = 1 << 10
};

typedef struct {
    uint16_t flags;
    uint32_t value;
} FieldEnvironmentPacket;

static inline bool FieldEnvironmentHost_Enabled(void) {
    return CVarGetInteger(FIELD_ENV_CVAR("Enabled"), 0) && CVarGetInteger(FIELD_ENV_CVAR("Strength"), 100) > 0;
}

// Scale the vertical envelope separately from its optical density. Neither
// the dedicated cavern profile nor a dry room receives outdoor weather.
static inline uint16_t FieldEnvironmentHost_Weather(unsigned capture, bool exterior, unsigned strike) {
    if (!exterior)
        return 0;
    unsigned flags = (strike & 31u) << FIELD_STORM_SHIFT;
    if (capture & FIELD_CAPTURE_MIST) {
        const int height = CVarGetInteger(FIELD_ENV_CVAR("FogHeight"), 65);
        const unsigned clamped = height < 35 ? 35u : height > 100 ? 100u : (unsigned)height;
        flags |= (100u - clamped) << FIELD_FOG_HEIGHT_SHIFT;
    }
    if (strike && (capture & FIELD_CAPTURE_ENVIRONMENT) && CVarGetInteger(FIELD_ENV_CVAR("Storm"), 1))
        flags |= FIELD_FOG_STORM;
    return (uint16_t)flags;
}

// Carry only values from the selected weather presentation, never a save/scene
// pointer. Native weather has no seasonal grade and no summer heat.
static inline FieldEnvironmentPacket FieldEnvironmentHost_Packet(unsigned capture, uint16_t clock, int season,
                                                                 bool exterior, bool wooded, bool hot, bool liquid) {
    FieldEnvironmentPacket packet = { 0 };
    if (!(capture & (FIELD_CAPTURE_ENVIRONMENT | FIELD_CAPTURE_ACTORS)))
        return packet;
    const int strength = CVarGetInteger(FIELD_ENV_CVAR("Strength"), 100);
    if (strength <= 0)
        return packet;
    if (season < 0 || season > 3)
        season = 4;
    // Array order is the low ten bits of the renderer packet.
    const struct {
        const char* key;
        bool eligible;
    } effects[] = {
        { FIELD_ENV_CVAR("Lamps"), true },
        { FIELD_ENV_CVAR("Occlusion"), true },
        { FIELD_ENV_CVAR("Caustics"), liquid },
        { FIELD_ENV_CVAR("Shafts"), exterior && wooded },
        { FIELD_ENV_CVAR("Canopy"), exterior && wooded },
        { FIELD_ENV_CVAR("Motes"), exterior && wooded },
        { FIELD_ENV_CVAR("Distance"), exterior },
        { FIELD_ENV_CVAR("Heat"), exterior && hot && season == 1 },
        { FIELD_ENV_CVAR("Clouds"), exterior && !wooded },
        { FIELD_ENV_CVAR("Seasons"), exterior && season != 4 },
    };
    if (capture & FIELD_CAPTURE_ENVIRONMENT) {
        for (unsigned i = 0; i < sizeof(effects) / sizeof(effects[0]); ++i) {
            if (effects[i].eligible && CVarGetInteger(effects[i].key, 1))
                packet.flags |= (uint16_t)(1u << i);
        }
    }
    if (capture & FIELD_CAPTURE_ACTORS) {
        if (CVarGetInteger(FIELD_ENV_CVAR("FireArrows"), 1))
            packet.flags |= FIELD_EMITTER_FIRE;
        if (CVarGetInteger(FIELD_ENV_CVAR("Magic"), 1))
            packet.flags |= FIELD_EMITTER_MAGIC;
        if (CVarGetInteger(FIELD_ENV_CVAR("Fairies"), 1))
            packet.flags |= FIELD_EMITTER_FAIRY;
        if (CVarGetInteger(FIELD_ENV_CVAR("Forms"), 1))
            packet.flags |= FIELD_EMITTER_FORM;
    }
    if (packet.flags && !(capture & FIELD_CAPTURE_MIST))
        packet.flags |= FIELD_ENV_WITHOUT_MIST;
    packet.value = clock | ((uint32_t)season << 16) | ((uint32_t)(strength > 100 ? 100 : strength) << 24);
    return packet;
}
