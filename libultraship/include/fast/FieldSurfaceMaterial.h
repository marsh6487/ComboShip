#pragma once

// Additional flags in the existing 16-bit FieldWater begin packet (field 7).
// Shared by both native hosts and Fast3D; older packets retain their meaning.
#define FIELD_SURFACE_ACTOR 4096u
#define FIELD_SURFACE_ICE 8192u
#define FIELD_SURFACE_FALL 16384u
// With ICE: explicit ice-only display list, all nondegenerate faces.
// With FALL: no horizontal liquid replacement. Explicit River lists also identify lips and spray.
#define FIELD_SURFACE_ONLY 32768u

// Low half of field 10 is unused by legacy water-height packets. Hosts
// submit a homogeneous liquid scope, and reset it on every room boundary.
#define FIELD_WATER_POISON 1u
// Actor-owned water has no collision-box packet. An opaque poison surface
// must retain its native depth write before applying the liquid optics.
#define FIELD_WATER_ACTOR_STYLE 41u
#define FIELD_WATER_NATIVE_DEPTH 2u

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

// Grass packet 5 carries at most 510 brightness units. Its top bit requests
// the wooded understory without changing the command count or distant mode.
#define FIELD_GRASS_LIVING_FOREST 0x8000u

// Optional after grass field 5. Low 16 bits hold current and fading room
// numbers, one byte each. The payload carries native environment flags.
#define FIELD_GRASS_CONTEXT 62u

// Kokiri deposits its dirt-road decals in POLY_XLU, after opaque turf.
// Suspend, reopen for road-only capture, and emit the meadow once, in order.
#define FIELD_GRASS_WAIT_ROAD 43u
#define FIELD_GRASS_ROAD_BEGIN 44u
#define FIELD_GRASS_ROAD_END 45u

// Independent receiver selection in field 19. Low byte retains the original
// scene/material family. Old packets remain readable by the renderer.
// Bits 11..15 of wet receiver flags (19) and fog context (28).
// The same 0..31 strike envelope reaches both snapshots without another draw.
// Low byte of the receiver mode, independent of ground/building wetness.
#define FIELD_SCENE_LIGHT 0x80u
#define FIELD_SCENE_LIGHT_CVAR "gEnhancements.Graphics.DynamicSceneLighting"
#define FIELD_STORM_SHIFT 11u
#define FIELD_STORM_MASK 0xF800u
#define FIELD_WET_EXPLICIT 0x100u
#define FIELD_WET_GROUND 0x200u
#define FIELD_WET_BUILDINGS 0x400u
#define FIELD_WET_BUILDINGS_CVAR "gEnhancements.Graphics.DynamicBuildingWetness"
#define FIELD_RAIN_LENS_CVAR "gEnhancements.Graphics.RainCameraDrops"
#define FIELD_RAIN_LENS 46u

// Shared dynamic rain column stream. No pointer payload or new display-list opcode.
#define FIELD_ROOM_HAZE 52u
#define FIELD_COVER_GRID 50u
#define FIELD_COVER_HEIGHT 51u
#define FIELD_CAVERN_SHEETS 16u
// The Lake add-ons share room and high-water actor lists with ordinary scenery.
#define FIELD_HIDE_LAKE_FALLS 32u
// Dedicated, actor-local River lists. Their lips need no wall-slope heuristic.
#define FIELD_RIVER_CURTAIN 64u
#define FIELD_RIVER_STREAM 128u
#define FIELD_DOMAIN_CURTAIN 256u
#define FIELD_ROOM_SWAMP 512u
#define FIELD_DYNAMIC_RAIN_BEGIN 47u
#define FIELD_DYNAMIC_RAIN_COLUMN 48u
#define FIELD_DYNAMIC_RAIN_DRAW 49u
#define FIELD_DYNAMIC_RAIN_CVAR "gEnhancements.Graphics.DynamicRain"

// Optional outdoor lighting controls. Field 53 follows fog context 28.
// Flags 0..9 select effects, bit 10 disables ground mist, bit 11 selects the East Clock Town exterior.
// The payload packs the native clock (16), season (8) and strength (8).
#define FIELD_ENVIRONMENT 53u
#define FIELD_ENV_CVAR(name) "gEnhancements.Graphics.Environment." name

// R2. Bits 12..15 of FIELD_ENVIRONMENT enable independent, draw-scoped sources.
// Each record in the opaque list carries two signed positions and an RGBA light.
// Previous position is optional. The stream never holds an actor pointer.
#define FIELD_EMITTER_FIRE 0x1000u
#define FIELD_EMITTER_MAGIC 0x2000u
#define FIELD_EMITTER_FAIRY 0x4000u
#define FIELD_EMITTER_FORM 0x8000u
#define FIELD_EMITTER_MASK 0xF000u
#define FIELD_EMITTER_FROM 54u
#define FIELD_EMITTER_POSITION 55u
#define FIELD_EMITTER_COLOR 56u

// The fog context (field 28) keeps the profile at bits 0..2 and the
// native flash at 11..15. Old streams use unscaled outdoor height.
#define FIELD_FOG_HEIGHT_SHIFT 3u
#define FIELD_FOG_HEIGHT_MASK 0x3F8u
#define FIELD_FOG_STORM 0x400u
