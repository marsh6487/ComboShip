#pragma once

// Additional flags in the existing 16-bit FieldWater begin packet (field 7).
// Shared by both native hosts and Fast3D; older packets retain their meaning.
#define FIELD_SURFACE_ACTOR 4096u
#define FIELD_SURFACE_ICE 8192u
#define FIELD_SURFACE_FALL 16384u
// With ICE: explicit ice-only display list, all nondegenerate faces.
// With FALL: only the steep waterfall faces, no horizontal liquid replacement.
#define FIELD_SURFACE_ONLY 32768u

#define FIELD_SURFACE_ICE_CVAR "gEnhancements.Graphics.DynamicIce"
#define FIELD_SURFACE_FALL_CVAR "gEnhancements.Graphics.DynamicWaterfalls"

// Field 38 extends an explicitly bracketed room/cascade without changing the
// 16-bit begin packet. Drying is seasonal gameplay, independent of shaders.
#define FIELD_SURFACE_POLICY 38u
#define FIELD_ROOM_DRY 1u
#define FIELD_ROOM_FALL 2u
#define FIELD_ROOM_WATER 4u
// Native Domain actor list includes the pool as well as the replaced cascade.
#define FIELD_DOMAIN_POOL_ONLY 8u

// Kokiri deposits its dirt-road decals in POLY_XLU, after opaque turf.
// Suspend, reopen for road-only capture, and emit the meadow once, in order.
#define FIELD_GRASS_WAIT_ROAD 43u
#define FIELD_GRASS_ROAD_BEGIN 44u
#define FIELD_GRASS_ROAD_END 45u
