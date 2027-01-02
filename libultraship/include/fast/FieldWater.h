#pragma once
#include "fast/FieldSurfaceMaterial.h"
#include <algorithm>
#include <array>
#include <string_view>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <vector>
#include <memory>

namespace Fast::FieldWater {
// spot00_room_0Vtx_014828 in the translucent 014E28 list. The same vertex
// resource is used by alternate time-of-day setups. Never match by tint.
inline constexpr uint64_t SurfaceHash = 0xb9cdbe68a4388a87ULL;
// A deferred wet ground pass reuses the private water GPU state, but never
// replaces native water batches. Its cap bounds CPU capture + GPU upload.
inline constexpr size_t InitialWetTriangles = 8192;
// Keep a safety ceiling for malformed display lists, but allow dense authored
// rooms eight times the previous capture budget. GPU storage grows on demand.
inline constexpr size_t MaxWetTriangles = 65536;
inline constexpr int UniformCount = 16;
inline constexpr unsigned FogTile = 128;
struct Vertex {
    float clip[4];
    float world[3]; // east, north, up in 60-unit lengths
    float material = 0.f; // 0=water, 1=turf, 2=stone/tile, 3=soil, 4=ice, 5=fall, 6=opaque ice
};
struct Uniforms {
    float eyeTime[4], rightX[4], upY[4], forwardLight[4];
    float depthMode[4], viewport[4], fog[4];
    float wetness[4];          // wet mode: amount, rain, foot X/Y; water: rain Y, cove Z, poison W
    float lightPosition[4][4]; // east, north, up, radius in 60-unit lengths (0=disabled)
    float lightColor[4][4]; // normalized RGB, reserved
    void Target(float width, float height, bool flip) {
        depthMode[2] = 1.f / width;
        depthMode[3] = 1.f / height;
        viewport[0] = (viewport[0] + .5f * viewport[2]) / width;
        viewport[1] = (viewport[1] + .5f * viewport[3]) / height;
        if (flip) viewport[1] = 1.f - viewport[1];
        viewport[2] *= .5f / width;
        viewport[3] *= (flip ? -.5f : .5f) / height;
    }
};
static_assert(sizeof(Uniforms) == UniformCount*16 && sizeof(Vertex) == 32);
static_assert(offsetof(Uniforms, wetness) == 7*16 && offsetof(Uniforms, lightPosition) == 8*16 &&
              offsetof(Uniforms, lightColor) == 12*16 && offsetof(Vertex,material) == 28);
// Live room water bounds are copied into the frame. Never dereference game
// memory from interpolated frames or retain a collision pointer across warps.
struct Pool {
    float x, y, z, width, depth;
    bool Contains(float px, float pz) const {
        return px >= x - 1.f && px <= x + width + 1.f && pz >= z - 1.f && pz <= z + depth + 1.f;
    }
};

// These exact material resources were inspected in the authored archives and
// native water lists. Do not use name substrings (e.g. waterfall rock, wet
// cliff, or an unrelated mod's pool). Flow includes lips and impact foam.
enum class WaterRole { Unknown, Pool, Mixed, Fall, PerimeterFall, Foam, Ice };
inline std::string_view WaterPath(std::string_view p) {
    if (p.starts_with("__OTR__")) p.remove_prefix(7);
    if (p.starts_with("@oot:")) p.remove_prefix(5);
    if (p.starts_with("@mm:")) p.remove_prefix(4);
    if (p.starts_with("alt/")) p.remove_prefix(4);
    return p;
}
// Both Southern Swamp revisions use these native water materials. Match
// their full resource identities, including the exporter room aliases.
inline bool SwampPool(std::string_view path) {
    path = WaterPath(path);
    constexpr std::string_view prefix = "scenes/nonmq/";
    if (!path.starts_with(prefix)) return false;
    path.remove_prefix(prefix.size());
    const auto slash = path.find('/');
    if (slash == path.npos) return false;
    auto scene = path.substr(0, slash);
    if (scene.ends_with("_scene")) scene.remove_suffix(6);
    const auto leaf = path.substr(slash + 1);
    if (scene == "Z2_20SICHITAI")
        return leaf == "Z2_20SICHITAI_room_00Tex_01CB88" ||
               leaf == "Z2_20SICHITAITex_00F360" ||
               leaf == "Z2_20SICHITAI_room_02Tex_00DCE0";
    return (scene == "Z2_20SICHITAI2" && leaf == "Z2_20SICHITAI2Tex_00D8F0") ||
           (scene == "Z2_24KEMONOMITI" && leaf == "Z2_24KEMONOMITITex_002730");
}

inline uint8_t RegionalPoolCode(std::string_view path) {
    return SwampPool(path) ? (WaterPath(path).find("Z2_24KEMONOMITI") != std::string_view::npos ? 2 : 1) : 0;
}

inline WaterRole Role(std::string_view p) {
    p = WaterPath(p);
    using R=WaterRole;
    // December continuous cliff/waterfall add-on; distinct from the bridge curtain.
    if (p=="custom/cor/lake_hylia_continuous_cliff/waterfall_tex") return R::PerimeterFall;
    if (p=="custom/cor/lake_hylia_great_bay_curtain/curtain_tex" ||
        p=="custom/cor/kokiri_graveyard_passage/waterfall_tex" ||
        p=="scenes/shared/spot09_scene/spot09_sceneTex_00F160" ||
        p=="objects/object_spot07_object/object_spot07_object_Tex_004930") return R::Fall;
    if (p=="custom/cor/lake_hylia_continuous_cliff/foam_tex" ||
        p=="custom/cor/lake_hylia_splash_impact/whitewater_tex" ||
        p=="custom/cor/lake_hylia_splash_impact/spray_tex" ||
        p=="custom/cor/lake_hylia_splash_impact/droplets_tex" ||
        p=="custom/cor/lake_hylia_great_bay_curtain/impact_tex" ||
        p=="custom/cor/kokiri_graveyard_passage/whitewater_tex" ||
        p=="custom/cor/kokiri_graveyard_passage/spray_tex" ||
        p=="scenes/shared/spot04_scene/s04_kawa_03_3DA00" ||
        p=="scenes/shared/spot04_scene/spot04_room_0Tex_019290" ||
        p=="scenes/shared/spot04_scene/spot04_room_0Tex_019A90" ||
        p=="scenes/shared/spot09_scene/spot09_sceneTex_00E960" ||
        p=="objects/object_spot07_object/object_spot07_object_Tex_004130" ||
        p=="objects/object_spot07_object/object_spot07_object_Tex_005130") return R::Foam;
    if (p=="scenes/shared/spot04_scene/spot04_room_0Tex_018A90" ||
        p=="scenes/shared/spot09_scene/spot09_sceneTex_00E160" ||
        p=="objects/object_spot07_object/object_spot07_object_Tex_003930") return R::Mixed;
    if (p=="scenes/shared/spot04_scene/s04_kawa_02_3CF80") return R::Fall;
    if (p=="scenes/shared/spot04_scene/s04_kawa_01_3C500" ||
        p=="scenes/shared/spot10_scene/spot10_room_3Tex_0052A8") return R::Pool;
    if (p=="objects/object_spot07_object/object_spot07_object_Tex_005530" ||
        p=="objects/object_spot07_object/object_spot07_object_Tex_005D30") return R::Ice;
    return R::Unknown;
}
// Fast3D uses bottom-left framebuffer pixel coordinates for its applied
// viewport/scissor. The receiver's native scissor belongs to the captured
// triangles, NOT whichever opaque actor happens to draw before replay.
struct ReceiverScissor {
    int x, y, width, height;
    bool operator==(const ReceiverScissor&) const = default;
};
struct ReceiverRange {
    size_t first, count;
    ReceiverScissor scissor;
};
// Two archive-backed intensity channels. GPU slot 3 belongs to fog on
// the separate fog program and is otherwise free during the ice pass.
struct IceLayers {
    unsigned size = 0;
    std::vector<uint8_t> rg;

    // HD O2Rs can retain the original RGBA16 type with a raw RGBA8 payload.
    // Use the green channel as the intensity carrier on both backends.
    bool Set(unsigned layer, const uint8_t* data, size_t bytes, unsigned width, unsigned height, bool rgba8) {
        if (layer > 1 || !data || width < 2 || width > 2048 || width % 2 || height != width ||
            (size && size != width) || bytes < (rgba8 ? 4u : 2u) * width * width)
            return false;
        size = width;
        rg.resize(2u * width * height);
        for (size_t i = 0; i < rg.size() / 2; ++i) {
            if (rgba8) {
                rg[2 * i + layer] = data[4 * i + 1];
            } else {
                const unsigned green = ((data[2 * i] & 7u) << 2) | (data[2 * i + 1] >> 6);
                rg[2 * i + layer] = uint8_t((green << 3) | (green >> 2));
            }
        }
        return true;
    }
};
// Keep the original 16-vector packet ABI for existing water, fog and lens callers.
struct Shelter {
    float origin[4]{};
    float top[52]{};
    // Additional fog-only constants; the original fourteen cover vectors stay unchanged.
    std::array<float, 16> effectStrength{ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
    void Begin(int x, int z) {
        origin[0] = float(x) * 1.5f;
        origin[1] = float(z) * 1.5f;
        origin[2] = 1.f;
        std::fill_n(top, 52, -1000.f);
    }
    void Column(unsigned index, int height) {
        if (index < 49)
            top[index] = float(height) / 60.f;
    }
};
struct Upload {
    Uniforms params;
    Shelter shelter;
};
static_assert(sizeof(Upload) == 34 * 16);
struct Batch {
    Shelter shelter{};
    bool rainOverlay = false;
    std::shared_ptr<const IceLayers> iceLayers;
    Uniforms params{};
    std::vector<Vertex> vertices;
    std::vector<ReceiverRange> receiverRanges;
    template <typename Rect> void RecordReceiverScissor(size_t first, const Rect& rect) {
        if (first >= vertices.size())
            return;
        const ReceiverScissor scissor{ int(rect.x), int(rect.y), int(rect.width), int(rect.height) };
        const size_t count = vertices.size() - first;
        if (!receiverRanges.empty()) {
            auto& last = receiverRanges.back();
            if (last.first + last.count == first && last.scissor == scissor) {
                last.count += count;
                return;
            }
        }
        receiverRanges.push_back({ first, count, scissor });
    }
    // Optional fullscreen fog receiver grid (height, water openness, validity, wake).
    std::vector<std::array<float,4>> fogGrid;
    bool FogMode() const { return params.fog[3]>2.5f && fogGrid.size()==FogTile*FogTile; }
    bool LensMode() const { return lightMode && params.fog[3]==-2.f; }
    uint64_t slots = 0;
    bool active = false;
    bool reflect = true, lightMode = false;
    float seconds = 0, light = 1;
    std::array<Pool, 32> pools{};
    // Keep the common path inline. Winter rooms may contain more water
    // boxes than the liquid pass budgets, including unbound additions.
    std::vector<Pool> winterOverflow;
    unsigned count = 0, next = 0;
    bool actor = false, ice = false, waterfall = false, surfaceOnly = false;
    bool nativeDepthOverlay = false;
    uint16_t policy = 0;
    bool hasPolicy = false;
    void Policy(uint16_t flags) {
        if (!active)
            return;
        hasPolicy = true;
        policy = flags &
                 (FIELD_ROOM_DRY | FIELD_ROOM_FALL | FIELD_ROOM_WATER | FIELD_DOMAIN_POOL_ONLY | FIELD_CAVERN_SHEETS |
                  FIELD_HIDE_LAKE_FALLS | FIELD_RIVER_CURTAIN | FIELD_RIVER_STREAM | FIELD_DOMAIN_CURTAIN | FIELD_ROOM_SWAMP);
    }
    void Reset() {
        iceLayers.reset();
        shelter = {};
        rainOverlay = false;
        active = actor = ice = waterfall = surfaceOnly = hasPolicy = nativeDepthOverlay = false;
        policy = 0;
        slots = count = next = 0;
        vertices.clear();
        receiverRanges.clear();
        fogGrid.clear();
        std::fill_n(params.wetness,4,0.f);
    }
    void Bounds(unsigned field, uint16_t extent, int32_t value) {
        if (!active || actor)
            return;
        if (count >= pools.size()) {
            if (!ice || count >= 65535u)
                return;
            if (count - pools.size() >= winterOverflow.size()) {
                if (field != 10)
                    return;
                winterOverflow.emplace_back();
            }
        }
        Pool& p = count < pools.size() ? pools[count] : winterOverflow[count - pools.size()];
        if (field == 10) {
            p.y = float(value);
            params.wetness[3] = !ice && extent == FIELD_WATER_POISON ? 1.f : 0.f;
            next = 11;
        } else if (field == next && field == 11 && extent) {
            p.x = float(value);
            p.width = float(extent);
            next = 12;
        } else {
            if (field == next && field == 12 && extent) {
                p.z = float(value);
                p.depth = float(extent);
                ++count;
            }
            next = 0;
        }
    }

    // Sloped river runs can straddle successive water boxes. Require a
    // substantial horizontal projection and a point near the authored level.
    // A vertical fall or bank must never get a horizontal reflection.
    template <typename V>
    bool IsSurface(const V& a, const V& b, const V& c, bool original, bool textured, std::string_view material) const {
        const float lo = std::min({a.wy, b.wy, c.wy}), hi = std::max({a.wy, b.wy, c.wy});
        if (original && hi - lo < .5f &&
            (std::abs(a.wy + 60.f) < .5f || std::abs(a.wy + 315.f) < .5f)) return true;
        if ((!actor && (!textured || !count)) || !std::isfinite(lo + hi)) return false;
        // The Kokiri overlay is white foam on top of the real water.
        if (material.ends_with("/s04_kawa_03_3DA00") || material.ends_with("/object_spot07_object_Tex_005530"))
            return false;
        const float ux = b.wx - a.wx, uy = b.wy - a.wy, uz = b.wz - a.wz;
        const float vx = c.wx - a.wx, vy = c.wy - a.wy, vz = c.wz - a.wz;
        const float nx = uy*vz - uz*vy, ny = uz*vx - ux*vz, nz = ux*vy - uy*vx;
        if (!(ny*ny > .0001f && nx*nx + nz*nz <= .16f * ny*ny)) return false;
        if (actor) return true; // Bracketed water display list only, including moving levels.
        const float x = (a.wx + b.wx + c.wx)/3.f, z = (a.wz + b.wz + c.wz)/3.f;
        // The extended Lost Woods pool raises the swim boundary to +1 while
        // retaining the stock -20 mesh. The original collision is still -20.
        const bool woodsPool = lo == -20.f && hi == lo &&
                               material.ends_with("/spot10_scene/spot10_room_3Tex_0052A8");
        for (unsigned i=0; i<count; ++i) {
            const Pool& p = i < pools.size() ? pools[i] : winterOverflow[i - pools.size()];
            if (woodsPool && p.y == 1.f && p.Contains(x,z)) return true;
            if (p.y < lo - 3.f || p.y > hi + 3.f) continue;
            if (p.Contains(x,z)) return true;
            // Long shore triangles sometimes extend beyond the swimmable area.
            auto touches = [&](const V& v) {
                return std::abs(v.wy-p.y) <= 3.f && p.Contains(v.wx,v.wz);
            };
            if (touches(a) || touches(b) || touches(c)) return true;
        }
        return false;
    }
    // A separate classifier for explicitly bracketed ice/falls. Frozen
    // seasonal pools still require the proven horizontal water selector.
    // Never infer a waterfall from an unscoped steep wall.
    template <typename V>
    float Material(const V& a, const V& b, const V& c, bool original, bool textured,
                   std::string_view texture, bool opaque, uint8_t regionalPool = 0) const {
        if (!hasPolicy && !ice && !waterfall)
            return IsSurface(a,b,c,original,textured,texture) ? 0.f : -1.f;
        const float ux=b.wx-a.wx, uy=b.wy-a.wy, uz=b.wz-a.wz;
        const float vx=c.wx-a.wx, vy=c.wy-a.wy, vz=c.wz-a.wz;
        const float nx=uy*vz-uz*vy, ny=uz*vx-ux*vz, nz=ux*vy-uy*vx;
        const float lateral=nx*nx+nz*nz, lengthSquared=lateral+ny*ny;
        if (!(lengthSquared>.0001f) || !std::isfinite(lengthSquared)) return -1.f;
        // -2 is an intentional native triangle omission, not a shader draw.
        // Preserve steep mixed faces, entire authored curtains/runoff and foam.
        if (hasPolicy) {
            // Room water meshes include long shore triangles outside swim
            // bounds; the exact authored water material is the receiver.
            // Never capture another material or any steep bank/sky plane.
            if (policy & FIELD_ROOM_SWAMP) {
                if (!regionalPool) regionalPool = RegionalPoolCode(texture);
                if (actor || !textured || opaque || !regionalPool || lateral > .16f * ny * ny)
                    return -1.f;
                const float level = regionalPool == 2 ? -190.f : 0.f;
                if (std::min({ a.wy, b.wy, c.wy }) < level - 3.f || std::max({ a.wy, b.wy, c.wy }) > level + 3.f)
                    return -1.f;
                return (policy & FIELD_ROOM_DRY) ? -2.f : ice ? 4.f : 0.f;
            }
            const auto role=textured ? Role(texture) : WaterRole::Unknown;
            const bool steep=lateral>4.f*ny*ny;
            const bool horizontal=lateral<=.16f*ny*ny;
            const bool pool=(role==WaterRole::Pool || role==WaterRole::Mixed) && horizontal;
            // Valley E160 wraps both 48-unit waterfall lips and the submerged
            // sides of the river (109+ units). Leave those deep skirts native.
            if (!actor && steep && role == WaterRole::Mixed &&
                WaterPath(texture) == "scenes/shared/spot09_scene/spot09_sceneTex_00E160" &&
                std::max({ std::abs(uy), std::abs(vy), std::abs(uy - vy) }) > 64.f)
                return -1.f;
            const bool fall=role==WaterRole::Fall || role==WaterRole::PerimeterFall || (role==WaterRole::Mixed && steep);
            // Require both the exact allowlisted material and Lake namespace.
            // Canopy, water, banks and other scenes keep their native paths.
            if ((policy & FIELD_HIDE_LAKE_FALLS) && (fall || role == WaterRole::Foam) &&
                WaterPath(texture).starts_with("custom/cor/lake_hylia_"))
                return -2.f;
            if (actor && waterfall && surfaceOnly && (policy & FIELD_DOMAIN_CURTAIN))
                return textured && !opaque ? 5.f : -1.f;
            if (actor && waterfall && surfaceOnly && (policy & (FIELD_RIVER_CURTAIN | FIELD_RIVER_STREAM))) {
                if (opaque || !textured)
                    return -1.f;
                // The standalone stream also has a horizontal contact fan.
                return (policy & FIELD_RIVER_STREAM) && horizontal ? 5.25f : 5.125f;
            }
            if ((policy & FIELD_ROOM_DRY) && (pool || original)) return -2.f;
            // Only the scoped liquid actor list in the Domain uses this bit.
            // Retain the flat pool even when only Dynamic Waterfalls is on.
            // The independent generated curtain and impact follow this draw.
            if (actor && (policy & FIELD_DOMAIN_POOL_ONLY)) {
                // The lower list's mixed texture includes a separate spillway
                // well outside the generated sheet. Keep its sloped lip too.
                if (role == WaterRole::Mixed && !horizontal && (policy & FIELD_ROOM_FALL))
                    return opaque ? -1.f : 5.f;
                if (role == WaterRole::Foam || role == WaterRole::Fall || (role == WaterRole::Mixed && !horizontal))
                    return -2.f;
                return pool && !opaque && (policy & FIELD_ROOM_WATER) ? 0.f : -1.f;
            }
            // 5.0625 uses the same fall shader with a scene-scale distance fade.
            if (!actor && (policy & FIELD_ROOM_FALL) && fall && !opaque)
                return role==WaterRole::PerimeterFall ? 5.0625f : 5.f;
            // Scoped impact/whitewater uses the native composite as the
            // opacity mask: no new solid quad across a transparent spray.
            if (role==WaterRole::Foam)
                return !opaque && ((policy & FIELD_ROOM_FALL) || waterfall) ? 5.25f : -1.f;
            if (!actor && fall) return -1.f;
            if (!actor && pool && ice)
                return opaque ? 6.f : 4.f;
            if (!actor && pool && (policy & FIELD_ROOM_WATER) && !opaque) return 0.f;
            if (!(policy & FIELD_ROOM_WATER) && !ice && !waterfall) return -1.f;
        }
        if (ice) {
            if (actor && surfaceOnly) return opaque ? 6.f : 4.f;
            // Explicit actor water lists and collision-bounded room surfaces
            // can become ice, but not unrelated opaque banks or walls.
            // OoT's seasonal substitution uses this exact texture; only undo
            // the old native liquid foam exclusion for the ice branch.
            const bool frozenTex=texture.ends_with("/object_spot07_object_Tex_005530");
            const bool pool=IsSurface(a,b,c,original,textured,frozenTex ? std::string_view{} : texture);
            if (!pool)
                return -1.f;
            if (opaque)
                return actor || original || Role(texture) == WaterRole::Ice ? 6.f : -1.f;
            return 4.f;
        }
        if (waterfall && actor && Role(texture)==WaterRole::Foam) return opaque ? -1.f : 5.25f;
        if (waterfall && actor && (lateral>4.f*ny*ny || Role(texture)==WaterRole::Fall || Role(texture)==WaterRole::PerimeterFall))
            return opaque ? -1.f : Role(texture)==WaterRole::PerimeterFall ? 5.0625f : 5.f;
        return !surfaceOnly && IsSurface(a,b,c,original,textured,texture) ? 0.f : -1.f;
    }
    void ActorStyle(uint16_t style) {
        if (!active || !actor || ice || waterfall) return;
        params.wetness[3] = (style & FIELD_WATER_POISON) ? 1.f : 0.f;
        nativeDepthOverlay = (style & FIELD_WATER_NATIVE_DEPTH) != 0;
    }
    void Cove() {
        if (!active || ice) return;
        params.wetness[2]=1.f;
        // A local optics exception: the lightweight branch has no scene/depth
        // snapshot, so it cannot refract the cove bed. Keep reflections off
        // when lightweight was requested, but retain the requested refraction.
        lightMode=false;
    }
    // Fall classes are spaced at least 1/16 apart. Use the low 1/64 for
    // inverse vertex alpha, preserving the eight-float upload on GL and D3D.
    // Compare only the class when batching triangles with varying coverage.
    bool SameMaterial(float material) const {
        const float first = vertices.front().material;
        return first == material ||
               (material >= 5.f && material <= 5.25f && first >= material && first <= material + 1.f / 64.f);
    }
    bool OverlayMode() const { return !vertices.empty() && (nativeDepthOverlay || vertices.front().material > 3.5f); }
    void Begin(uint32_t flags, uint32_t tick, float interpolation) {
        Reset();
        active = true;
        for (unsigned i=0;i<4;++i) {
            std::fill_n(params.lightPosition[i],4,0.f);
            std::fill_n(params.lightColor[i],4,0.f);
        }
        actor = (flags & FIELD_SURFACE_ACTOR) != 0;
        ice = (flags & FIELD_SURFACE_ICE) != 0;
        waterfall = (flags & FIELD_SURFACE_FALL) != 0;
        surfaceOnly = (flags & FIELD_SURFACE_ONLY) != 0;
        lightMode = (flags & 2048) != 0;
        reflect = !lightMode && (flags & 512) != 0;
        light = std::clamp(float(flags & 511) / 205.f, .30f, 1.06f);
        if (!(flags & 1024)) seconds = (tick + std::clamp(interpolation, 0.f, 1.f)) * .05f;
    }
    void Mark(size_t start, size_t count, bool surface) {
        if (!active || !count || start >= 64 || count > 64 - start) return;
        uint64_t mask = (~uint64_t(0) >> (64-count)) << start;
        slots = (slots & ~mask) | (surface ? mask : 0);
    }
    bool Match(unsigned a, unsigned b, unsigned c) const {
        return a < 64 && b < 64 && c < 64 && ((slots >> a) & (slots >> b) & (slots >> c) & 1);
    }
    // Fast3D stores the camera in P. Recover the interpolated eye and the
    // depth relation ndcZ = A + B / viewDistance for this projection.
    template <typename Matrix, typename Rect, typename Color>
    bool Camera(const Matrix& p, float aspect, const Rect& v, const Color& fog) {
        if (v.width <= 0 || v.height <= 0) return false;
        auto dot = [&](int i, int j) { return p[0][i]*p[0][j]+p[1][i]*p[1][j]+p[2][i]*p[2][j]; };
        float sx = std::sqrt(dot(0,0)), sy = std::sqrt(dot(1,1)), sw = std::sqrt(dot(3,3));
        if (!(sx > 0 && sy > 0 && sw > 0 && aspect > 0)) return false;
        float a = dot(2,3)/(sw*sw), b = (p[3][2]-a*p[3][3])/(sw*60.f);
        if (!(b < 0 && std::isfinite(a+b+aspect+sx+sy+sw))) return false;
        for (int i=0; i<3; ++i) {
            int j = i == 0 ? 0 : 3-i;
            float sign = i == 1 ? -1.f : 1.f;
            params.rightX[i] = sign*p[j][0]/sx;
            params.upY[i] = sign*p[j][1]/sy;
            params.forwardLight[i] = sign*p[j][3]/sw;
            params.eyeTime[i] = -(params.rightX[i]*p[3][0]/sx + params.upY[i]*p[3][1]/sy +
                                  params.forwardLight[i]*p[3][3]/sw)/60.f;
            if (!std::isfinite(params.eyeTime[i])) return false;
        }
        params.eyeTime[3] = seconds;
        params.rightX[3] = sx*aspect/sw;
        params.upY[3] = sy/sw;
        params.forwardLight[3] = light;
        params.depthMode[0] = a;
        params.depthMode[1] = b;
        params.viewport[0]=float(v.x); params.viewport[1]=float(v.y);
        params.viewport[2]=float(v.width); params.viewport[3]=float(v.height);
        params.fog[0]=fog.r/255.f; params.fog[1]=fog.g/255.f; params.fog[2]=fog.b/255.f;
        params.fog[3]=lightMode ? -1.f : (reflect ? 1.f : 0.f);
        return true;
    }
    template <typename V> void Add(const V& v, bool invertY, bool d3d, float material = 0.f) {
        vertices.push_back({{v.x, invertY ? -v.y : v.y, d3d ? .5f*(v.z+v.w) : v.z, v.w},
                            {v.wx/60.f, -v.wz/60.f, v.wy/60.f}, material});
    }
};
// Captured once per successful sky draw, reused by the current frame's
// reflective pools only. No extra target, sky render or constant buffer.
// In a liquid batch wetness.x is free and lightColor[].w is reserved.
// Wet contacts, lens and fog have their own batches and distinct layouts.
struct CelestialFrame {
    float night = 0.f;
    std::array<float, 4> optics{};

    void Capture(const Uniforms& sky, uint32_t rgb) {
        const float height = std::cos((sky.lightPosition[0][0] - .5f) * 6.2831853f);
        const float day = std::clamp((height + .15f) / .34f, 0.f, 1.f);
        night = 1.f - day * day * (3.f - 2.f * day);
        // RGB24 fits exactly in float. MM's native moon is reflected only
        // through the real scene capture, never through the OoT crescent.
        optics = { sky.wetness[3] > .5f ? -1.f : float(rgb & 0xffffffu), sky.lightPosition[0][3], sky.eyeTime[3],
                   sky.wetness[0] * sky.lightPosition[0][2] };
    }

    void Apply(Batch& water) const {
        if (!water.active || !water.reflect || water.lightMode || water.ice || night <= .001f)
            return;
        water.params.wetness[0] = night;
        for (size_t i = 0; i < optics.size(); ++i)
            water.params.lightColor[i][3] = optics[i];
    }
};
// Local waterfall and spray overlays read only the pixel they shade. Copy
// their conservative raster bounds, not the whole target for every native
// Fast3D flush. Ice, reflective/refractive water, wet SSR and fog require
// a full snapshot because their rays can sample arbitrary screen pixels.
struct SnapshotRect {
    int x0, y0, x1, y1;
    bool Full(int w,int h) const { return x0==0 && y0==0 && x1==w && y1==h; }
};
// Refractive camera beads only sample a few pixels beyond their own quad.
// Copy those disjoint color regions, not the depth buffer or a full screen.
// Invalid or excessive coverage falls back to the analytic drop shader.
struct LensCopies {
    std::array<SnapshotRect,16> rects{};
    unsigned count=0;
    int64_t pixels=0;
};
// Falling rain uses at most 2.5 pixels of displacement plus bilinear filtering.
// Camera beads use a separate, resolution-dependent optical radius.
// A split drop starts at the narrow tip. A compact drop spans [-1,1]
// on its first edge. Both have exactly one refraction rectangle.
inline constexpr size_t RainSections = 4;
inline size_t RainVertexCount(const Vertex& first) {
    return first.world[0] > -.5f ? 6 * RainSections : 6;
}
inline constexpr float RainCopyPadding = 4.f;
inline LensCopies LensSnapshotRects(const Batch& b,int width,int height,bool topLeft) {
    LensCopies out;
    if (!b.LensMode() || width<=0 || height<=0 || b.vertices.size()%6!=0) return out;
    const auto& vp=b.params.viewport;
    if (!(vp[2]>0.f && vp[3]>0.f && std::isfinite(vp[0]+vp[1]+vp[2]+vp[3]))) return out;
    // GLSL/HLSL lens displacement is capped to this amount plus filtering.
    const float pad = b.rainOverlay ? RainCopyPadding : std::ceil(std::clamp(float(height) * .008f, .5f, 8.f)) + 2.f;
    for(size_t first=0;first<b.vertices.size();first+=6) {
        const float material=b.vertices[first].material;
        // World-space foreground rain shares the lens's bounded color copy.
        // All other rain, mist, and lens trails remain optically lightweight.
        const bool foreground=b.rainOverlay && material>=19.f && material<19.5f;
        if (!foreground && (b.rainOverlay || material!=14.f)) continue;
        float xmin=float(width),ymin=float(height),xmax=0.f,ymax=0.f;
        const size_t end=first+(foreground ? RainVertexCount(b.vertices[first]) : 6);
        if(end>b.vertices.size()) return {};
        for(size_t i=first;i<end;++i) {
            const auto& v=b.vertices[i];
            if(v.material!=material || !(v.clip[3]>.001f) ||
               (!foreground && v.clip[3]!=1.f) || !std::isfinite(v.clip[0]+v.clip[1]+v.clip[3])) return {};
            const float x=vp[0]+(.5f+.5f*v.clip[0]/v.clip[3])*vp[2];
            const float y0=vp[1]+(.5f+.5f*v.clip[1]/v.clip[3])*vp[3];
            const float y=topLeft?float(height)-y0:y0;
            xmin=std::min(xmin,x);xmax=std::max(xmax,x);
            ymin=std::min(ymin,y);ymax=std::max(ymax,y);
        }
        first=end-6;
        SnapshotRect box{int(std::floor(std::clamp(xmin-pad,0.f,float(width)))),
                         int(std::floor(std::clamp(ymin-pad,0.f,float(height)))),
                         int(std::ceil(std::clamp(xmax+pad,0.f,float(width)))),
                         int(std::ceil(std::clamp(ymax+pad,0.f,float(height))))};
        if(box.x0>=box.x1 || box.y0>=box.y1) continue;
        // Coalesce overlapping copies, never bridge distant peripheral drops.
        for(unsigned j=0;j<out.count;) {
            const auto& r=out.rects[j];
            if(box.x0<=r.x1 && box.x1>=r.x0 && box.y0<=r.y1 && box.y1>=r.y0) {
                const SnapshotRect merged{ std::min(box.x0, r.x0), std::min(box.y0, r.y0), std::max(box.x1, r.x1),
                                           std::max(box.y1, r.y1) };
                // Intersecting thin streaks can enclose a much larger empty
                // region. Never exceed their individual reservations.
                auto area = [](const SnapshotRect& v) { return int64_t(v.x1 - v.x0) * (v.y1 - v.y0); };
                if (b.rainOverlay && area(merged) > area(box) + area(r)) {
                    ++j;
                    continue;
                }
                box = merged;
                out.rects[j]=out.rects[--out.count]; j=0;
            } else ++j;
        }
        if(out.count==out.rects.size()) return {};
        out.rects[out.count++]=box;
    }
    for(unsigned i=0;i<out.count;++i) {
        const auto& r=out.rects[i];
        out.pixels+=int64_t(r.x1-r.x0)*(r.y1-r.y0);
    }
    if(out.pixels*(b.rainOverlay ? 32 : 10)>int64_t(width)*height) return {}; // bounded budget, no full snapshot fallback
    return out;
}
inline SnapshotRect LocalSnapshotBounds(const Batch& b,int width,int height,bool topLeft) {
    const SnapshotRect full{0,0,width,height};
    if (width<=0 || height<=0 || b.vertices.empty() || b.FogMode()) return full;
    const auto& vp=b.params.viewport;
    if (!(vp[2]>0.f && vp[3]>0.f && std::isfinite(vp[0]+vp[1]+vp[2]+vp[3]))) return full;
    float xmin=float(width), ymin=float(height), xmax=0.f, ymax=0.f;
    const bool dryFilm=b.params.fog[3]>1.5f && b.params.fog[3]<2.5f && b.params.wetness[0]<=.27f;
    for (const auto& v:b.vertices) {
        if ((v.material > 3.5f && v.material < 4.5f) || (v.material > 5.5f && v.material < 6.5f))
            return full;
        if (!(v.material > 4.5f && v.material < 5.5f) && !dryFilm)
            return full;
        // A perspective clip crossing may produce viewport-edge vertices;
        // on ambiguous data retain the original full snapshot.
        if (!(v.clip[3]>.001f) || !std::isfinite(v.clip[0]+v.clip[1]+v.clip[2]+v.clip[3])) return full;
        float x=vp[0]+(.5f+.5f*v.clip[0]/v.clip[3])*vp[2];
        float y=vp[1]+(.5f+.5f*v.clip[1]/v.clip[3])*vp[3];
        if (topLeft) y=float(height)-y;
        if (!std::isfinite(x) || !std::isfinite(y)) return full;
        xmin=std::min(xmin,x); xmax=std::max(xmax,x);
        ymin=std::min(ymin,y); ymax=std::max(ymax,y);
    }
    // Two pixels cover linear color filtering and edge rasterization.
    SnapshotRect box{int(std::floor(std::clamp(xmin-2.f,0.f,float(width)))),
                     int(std::floor(std::clamp(ymin-2.f,0.f,float(height)))),
                     int(std::ceil(std::clamp(xmax+2.f,0.f,float(width)))),
                     int(std::ceil(std::clamp(ymax+2.f,0.f,float(height))))};
    if (box.x0>=box.x1 || box.y0>=box.y1) return full;
    const int64_t area=int64_t(box.x1-box.x0)*(box.y1-box.y0);
    return area*10>=int64_t(width)*height*9 ? full : box;
}
// End-of-present intervals include pacing and waits. This is not a GPU timer.
// A setting, size, or scene transition starts a new sample window.
struct FrameProbe {
    static constexpr int Window = 180;
    uint32_t mode = 0, previous = 0, width = 0, height = 0, samples = 0;
    bool water = false, grass = false;
    int count = 0, waterFrames = 0, grassFrames = 0;
    uint64_t last = 0;
    // CPU wall time around generation/submission, including driver stalls;
    // never label it GPU execution time. Opt-in existing FieldPerf measure.
    struct Work {
        uint64_t nanos=0, calls=0, triangles=0;
    };
    std::array<Work,6> frameWork{}, totalWork{}; // grass, water/ice/cascade, wet/light, fog, rain, lens/runoff
    bool Measuring() const { return mode != 0 || previous != 0; }
    void Note(unsigned pass,uint64_t elapsed,uint64_t triangles) {
        if (pass>=frameWork.size()) return;
        auto& work=frameWork[pass];
        work.nanos+=elapsed; ++work.calls; work.triangles+=triangles;
    }
    double CpuMS(unsigned pass) const { return double(totalWork[pass].nanos)*1.e-6/Window; }
    double Calls(unsigned pass) const { return double(totalWork[pass].calls)/Window; }
    double Triangles(unsigned pass) const { return double(totalWork[pass].triangles)/Window; }
    double times[Window]{}, median = 0, p95 = 0, fps = 0;
    void Start() { mode = 0; water = grass = false; frameWork={}; }
    bool Finish(uint64_t now, uint32_t w, uint32_t h, uint32_t msaa) {
        if (!mode || mode != previous || w != width || h != height || msaa != samples ||
            now <= last || now - last > 1000000000ULL) {
            count = waterFrames = grassFrames = 0;
            totalWork={};
            last = now;
            previous = mode;
            width = w; height = h; samples = msaa;
            return false;
        }
        times[count++] = double(now - last) * .000001;
        last = now;
        waterFrames += water;
        grassFrames += grass;
        for (unsigned i=0;i<frameWork.size();++i) {
            totalWork[i].nanos+=frameWork[i].nanos;
            totalWork[i].calls+=frameWork[i].calls;
            totalWork[i].triangles+=frameWork[i].triangles;
        }
        if (count < Window) return false;
        std::sort(times, times+Window);
        median = .5*(times[89]+times[90]);
        p95 = times[170];
        double total = 0;
        for (auto t : times) total += t;
        fps = 1000.*Window/total;
        previous = 0;
        return true;
    }
};
} // namespace Fast::FieldWater
