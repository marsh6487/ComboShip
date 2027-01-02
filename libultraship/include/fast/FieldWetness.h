#pragma once
#include "fast/FieldGrass.h"
#include "fast/FieldWater.h"
#include "fast/FieldRainRunoff.h"
#include <array>
#include <cmath>
#include <string_view>

namespace Fast::FieldWetness {
// Material identities 10/11 are also shader receiver classes. 12 is
// capture-only: an opaque, unnamed MM outdoor texture stays porous on the
// ground, but can receive architecture film on a steep face.
inline constexpr unsigned ScytheAtlas = 16; // Capture only. The atlas also covers walls and ceiling.
inline constexpr unsigned WallFilm = 10, RoofFilm = 11, OutdoorUnknown = 12, BuildingUnknown = 15;
// The host brackets static opaque scene/room draws only. Resource identity,
// slope and floor-height restrict which of those polygons can receive a film.
// No generic actor, object, water or UI texture can enter this pass.
inline unsigned Material(std::string_view path, unsigned mode, bool extendedBuildings = false,
                         bool exposedGround = false) {
    const bool mm=mode==1 || mode==2 || mode==6;
    const bool urban=mode==1 || mode==3;
    if (mode>6) return 0;
    if (path.starts_with("__OTR__")) path.remove_prefix(7);
    if (path.starts_with("@mm:")) {
        if (!mm) return 0;
        path.remove_prefix(4);
    } else if (path.starts_with("@oot:")) {
        if (mm) return 0;
        path.remove_prefix(5);
    }
    if (path.starts_with("alt/")) path.remove_prefix(4);
    // A dedicated damp-stone class is used only by the exact Domain/Hall
    // room namespaces. Floors use the normal puddle shader; steep walls
    // receive the restrained film, not horizontal reflection.
    if (mode==5 || mode==6) {
        const bool domain=mode==5 && (path.starts_with("scenes/shared/spot07_scene/") ||
                                      path.starts_with("custom/prelude/spot07_scene/") ||
                                      path.starts_with("custom/prelude/zoras_domain/"));
        const bool zora=mode==6 && (path.starts_with("scenes/nonmq/Z2_33ZORACITY/") ||
                                    path.starts_with("scenes/nonmq/Z2_31MISAKI/") ||
                                    path.starts_with("scenes/nonmq/Z2_35TAKI/") ||
                                    path.starts_with("scenes/nonmq/Z2_33ZORACITY_scene/") ||
                                    path.starts_with("scenes/nonmq/Z2_31MISAKI_scene/") ||
                                    path.starts_with("scenes/nonmq/Z2_35TAKI_scene/"));
        if (!domain && !zora) return 0;
        if (FieldWater::Role(path)!=FieldWater::WaterRole::Unknown) return 0;
        // Rain-exposed MM coast rooms can have damp floors and architecture
        // enabled together. Keep both named wall and roof classes intact.
        if (mode == 6 && extendedBuildings) {
            const auto exterior = Material(path, 2, true);
            if (exterior == RoofFilm || exterior == WallFilm)
                return exterior;
        }
        // POC3's authored Domain room materials: these are exact stone,
        // paving and stair textures. Unlike the generic nearby-floor
        // selector, their film is scene-anchored, including upper tiers.
        if (domain && path.starts_with("scenes/shared/spot07_scene/")) {
            const auto leaf=path.substr(path.find_last_of('/')+1);
            constexpr std::string_view stone[]={
                "s07_kabe_01_80", "s07_kabe_02_A880", "s07_kabe_03_15080",
                "s07_kaidan_01_17A80", "s07_kmn_01_1A480", "s07_kmn_02_DC80",
                "s07_yuka_01_2DF80", "s07_yuka_02_38780", "s07_yuka_03_3DB80",
                "s07_tura_01_2CA80"
            };
            if (std::find(std::begin(stone),std::end(stone),leaf)!=std::end(stone)) return 8;
            // Animated caustics, cutout plants and decorative motifs are
            // not stone receivers. Retain legacy native texture fallback.
            if (leaf.starts_with("s07_")) return 0;
        }
        auto includes = [&](std::string_view word) { return path.find(word)!=path.npos; };
        if (includes("water") || includes("Water") || includes("caustic") || includes("kawa") ||
            includes("foam") || includes("banner") || includes("fence") || includes("roof") ||
            includes("Door") || includes("door") || includes("Entrance") || includes("ice") ||
            includes("grass") || includes("foliage")) return 0;
        return 7;
    }
    if (mode==4) {
        // Exact authored/non-MQ cavern glacial materials inspected in the
        // R2 overhaul and clear-ice floor add-on. Exclude the opaque baked
        // atlas, rocky banks, carved door/puzzle tiles, props and wall mist.
        constexpr std::string_view prefix="scenes/nonmq/ice_doukutu_scene/";
        if (!path.starts_with(prefix)) return 0;
        path.remove_prefix(prefix.size());
        if (path == "ice_doukutu_cor_room_3_baked_ice")
            return ScytheAtlas;
        // Preserve the authored crystal-floor resource, including its exact
        // canonical alias. The independent addon supplies both identities.
        constexpr std::string_view ice[]={
            "cor_ice_cavern_wolfos_floor",
            "ice_doukutu_room_0Tex_002F50","ice_doukutu_room_0Tex_005F50","ice_doukutu_room_0Tex_007678",
            "ice_doukutu_room_1Tex_004110","ice_doukutu_room_1Tex_007110","ice_doukutu_room_1Tex_008110",
            "ice_doukutu_room_1Tex_009110",
            "ice_doukutu_room_1Tex_00BD30",
            "ice_doukutu_room_2Tex_001730","ice_doukutu_room_2Tex_002730","ice_doukutu_room_2Tex_003AF8","ice_doukutu_room_2Tex_004AF8",
            "ice_doukutu_room_3Tex_003208","ice_doukutu_room_3Tex_003A08","ice_doukutu_room_3Tex_006090",
            "ice_doukutu_room_4Tex_0028E0","ice_doukutu_room_4Tex_0030E0","ice_doukutu_room_4Tex_0038E0",
            "ice_doukutu_room_4Tex_004650","ice_doukutu_room_4Tex_005650",
            "ice_doukutu_room_5Tex_004648","ice_doukutu_room_5Tex_005E48","ice_doukutu_room_5Tex_007878",
            "ice_doukutu_room_6Tex_0029B0","ice_doukutu_room_6Tex_0039B0",
            "ice_doukutu_room_7Tex_001758","ice_doukutu_room_7Tex_0050E8",
            "ice_doukutu_room_9Tex_0044A0","ice_doukutu_room_9Tex_005CA0","ice_doukutu_room_9Tex_006CA0","ice_doukutu_room_9Tex_007690",
            "ice_doukutu_room_10Tex_001A28","ice_doukutu_room_10Tex_002A28","ice_doukutu_room_10Tex_003BD8",
            "ice_doukutu_room_11Tex_003128","ice_doukutu_room_11Tex_004848",
            "ice_doukutu_sceneTex_0100C0","ice_doukutu_sceneTex_0108C0"
        };
        return std::find(std::begin(ice),std::end(ice),path)!=std::end(ice) ? 6u : 0u;
    }
    auto contains = [&](std::string_view s) { return path.find(s) != path.npos; };
    if (contains("/interior/") || contains("/indoors/") || contains("/skybox/") || contains("/objects/"))
        return 0;
    // Canonical scene texture identities are cached. Match the texture leaf
    // case-insensitively, without treating an entire scene name as a material.
    const auto leaf = path.substr(path.find_last_of('/') + 1);
    auto named = [&](std::string_view word) {
        auto lower = [](char ch) { return ch >= 'A' && ch <= 'Z' ? char(ch - 'A' + 'a') : ch; };
        return std::search(leaf.begin(), leaf.end(), word.begin(), word.end(),
                           [&](char a, char b) { return lower(a) == b; }) != leaf.end();
    };
    // Kawara (roof tiles) shares a prefix with kawa (river).
    const bool roofTile = extendedBuildings && named("kawara");
    if (named("kawa") && !roofTile)
        return 0;
    for (auto word : { "water",   "foam",     "caustic", "snow",     "ice_",   "object_", "banner", "fence",
                       "saku",    "_ki_",     "tuta",    "foliage",  "leaves", "canopy",  "sky",    "cloud",
                       "ceiling", "interior", "indoor",  "door",     "window", "glass",   "sign",   "cloth",
                       "curtain", "fabric",   "metal",   "emissive", "lamp",   "flower",  "plant",  "vine" })
        if (named(word))
            return 0;
    if (exposedGround && (named("background") || named("treetop") || named("branch") || named("trunk") ||
                          FieldWater::Role(path) != FieldWater::WaterRole::Unknown))
        return 0;
    if ((extendedBuildings || exposedGround) &&
        (contains("/actors/") || contains("/props/") || named("billboard") || named("backdrop") || named("awning")))
        return 0;
    const bool roof = named("roof") || named("yane") || named("shingle") || named("thatch") || roofTile ||
                      (extendedBuildings && named("eaves"));
    const bool wall = named("wall") || named("kabe") || named("plaster") ||
                      (extendedBuildings &&
                       (named("facade") || named("stucco") || named("siding") || named("rampart") || named("parapet")));
    // Wood is wettable on identified architecture, not on arbitrary foliage
    // or decorative props. Preserve the exact ground texture allowlist.
    const bool woodOnly = named("wood") && !wall && !roof;
    const bool nativeScene = mm ? (path.starts_with("scenes/nonmq/Z2_") || path.starts_with("scenes/Z2_"))
                                : (path.starts_with("scenes/shared/") || path.starts_with("scenes/nonmq/") ||
                                   path.starts_with("scenes/mq/") || path.starts_with("custom/prelude/spot"));
    const bool masonry = named("brick") || named("masonry") || named("stonework");
    const bool authoredArchitecture =
        path.starts_with("custom/") && (roof || wall || masonry) && !contains("/actors/") && !contains("/props/");
    // Called only inside an explicitly rain-exposed opaque room bracket.
    // Unknown numeric textures may be walls or roofs, never new ground
    // puddles. Named ground/vegetation/backdrops remain excluded.
    auto buildingFallback = [&]() -> unsigned {
        if (!extendedBuildings || (!nativeScene && !authoredArchitecture) || named("background") || named("grass") ||
            named("turf") || named("dirt") || named("soil") || named("sand") || named("floor") || named("yuka") ||
            named("road") || FieldWater::Role(path) != FieldWater::WaterRole::Unknown)
            return 0;
        return roof ? RoofFilm : wall ? WallFilm : BuildingUnknown;
    };
    if (woodOnly && !urban)
        return buildingFallback();
    if (FieldGrass::IsGround(path,mm)) return 1;
    if (named("grass") || named("turf"))
        return 0;
    const bool dirt = named("dirt") || named("soil") || named("sand") || named("tsuchi") || named("_road_") ||
                      (exposedGround && named("road"));
    const bool tile =
        named("tile") || named("paving") || named("floor") || named("_iseki_") || (exposedGround && named("yuka"));
    const bool namedScene=path.starts_with("scenes/") || path.starts_with("custom/");
    auto architecture = [&]() -> unsigned { return roof ? RoofFilm : wall ? WallFilm : 0u; };
    if (!mm && urban && named("background"))
        return 0;
    if (!mm && !urban) {
        if (!path.starts_with("scenes/shared/spot") && !path.starts_with("custom/prelude/spot") &&
            !(exposedGround && nativeScene))
            return buildingFallback();
        if (const auto kind = architecture())
            return kind;
        if (path.ends_with("/s06_yuka_02_6B780") || path.ends_with("/s06_hatake_01_15D00") || dirt) return 3;
        if (tile || named("stone") || named("rock") || named("brick"))
            return 2;
        // Numeric room textures can be shared by banks and vertical faces.
        // Let the slope and local floor band select a porous surface.
        if (exposedGround && nativeScene && named("tex_"))
            return OutdoorUnknown;
        return buildingFallback();
    }
    if (!mm) {
        const bool market=namedScene && (contains("/market_day_scene/") || contains("/market_night_scene/") ||
            contains("/market_ruins_scene/") || contains("/market_alley_scene/") || contains("/market_alley_n_scene/") ||
            contains("/entra_scene/") || contains("/entra_n_scene/") || contains("/enrui_scene/") ||
            contains("/skiejer_market_oot/"));
        if (!market)
            return buildingFallback();
        if (const auto kind = architecture())
            return kind;
        return woodOnly ? BuildingUnknown : dirt ? 3 : 2;
    }
    if (contains("Z2_BACKTOWNTex_007A40") || contains("Z2_ALLEYTex_006AE0") ||
        contains("Z2_ALLEYTex_008100") || contains("Z2_00KEIKOKUTex_034098") ||
        contains("Z2_00KEIKOKUTex_037098")) return 0;
    if (urban) {
        const bool town=namedScene && (contains("/Z2_TOWN/") || contains("/Z2_ICHIBA/") ||
            contains("/Z2_BACKTOWN/") || contains("/Z2_CLOCKTOWER/") || contains("/Z2_ALLEY/") ||
            contains("/Z2_TOWN_scene/") || contains("/Z2_ICHIBA_scene/") || contains("/Z2_BACKTOWN_scene/") ||
            contains("/Z2_CLOCKTOWER_scene/") || contains("/Z2_ALLEY_scene/"));
        if (!town && !(path.starts_with("custom/") && (tile || contains("_yuka_")) && !architecture()))
            return buildingFallback();
        if (const auto kind = architecture())
            return kind;
        return woodOnly ? BuildingUnknown : dirt ? 3 : 2;
    }
    // Outdoor MM offset names cannot identify roof vs. ground. Retain the
    // porous floor class at replay; only eligible architectural slopes get
    // film. Only the older stream without explicit outdoor ground flags
    // still needs the legacy scene list.
    if (path.starts_with("custom/") && !architecture()) {
        if (dirt)
            return 3;
        if (tile)
            return 2;
    }
    if (!path.starts_with("scenes/nonmq/Z2_") && !(exposedGround && nativeScene))
        return buildingFallback();
    constexpr std::string_view outdoors[]={"Z2_00KEIKOKU","Z2_F01","Z2_ROMANYMAE","Z2_20SICHITAI",
        "Z2_20SICHITAI2","Z2_24KEMONOMITI","Z2_26SARUNOMORI","Z2_22DEKUCITY","Z2_10YUKIYAMANOMURA",
        "Z2_10YUKIYAMANOMURA2","Z2_17SETUGEN","Z2_17SETUGEN2","Z2_11GORONNOSATO","Z2_11GORONNOSATO2",
        "Z2_30GYOSON","Z2_31MISAKI","Z2_35TAKI","Z2_IKANA","Z2_IKANAMAE","Z2_BOTI"};
    if (!exposedGround) {
        auto scene = path.substr(13);
        scene = scene.substr(0, scene.find('/'));
        if (scene.ends_with("_scene"))
            scene.remove_suffix(6);
        if (std::find(std::begin(outdoors), std::end(outdoors), scene) == std::end(outdoors))
            return buildingFallback();
    }
    if (const auto kind = architecture())
        return kind;
    if (dirt)
        return 3;
    if (tile || named("stone") || named("rock") || named("brick"))
        return 2;
    return OutdoorUnknown;
}

// Static Ice Cavern rooms only. Some replacement packs bind an anonymous
// second texture. Constrain that fallback to the measured R2 floor planes
// (3DL_0030E0, 7Vtx_000150 and 8Vtx_000170), excluding pits and raised rims.
template <typename V> inline bool CavernFloor(const V& a, const V& b, const V& c) {
    auto plane = [](const V& v) {
        if (std::abs(v.wy + 4.f) < .25f && v.wx >= -51 && v.wx <= 662 && v.wz >= -750 && v.wz <= -21)
            return 3;
        if (std::abs(v.wy - 280.f) < .25f && v.wx >= -1624 && v.wx <= -581 && v.wz >= 439 && v.wz <= 1482)
            return 7;
        if (std::abs(v.wy - 172.f) < .25f && v.wx >= 444 && v.wx <= 1424 && v.wz >= -1762 && v.wz <= -495)
            return 8;
        return 0;
    };
    const int room = plane(a);
    return room && room == plane(b) && room == plane(c) &&
           std::abs((b.wx - a.wx) * (c.wz - a.wz) - (c.wx - a.wx) * (b.wz - a.wz)) > .01f;
}

// This selector is only used between the cavern room XLU markers.
// Reject vertical faces even when the room packs a shared ice atlas.
template <typename V> inline bool CavernSheet(const V& a, const V& b, const V& c, std::string_view path) {
    const auto kind = Material(path, 4);
    if (kind != 6 && kind != ScytheAtlas)
        return false;
    const float lo = std::min({ a.wy, b.wy, c.wy }), hi = std::max({ a.wy, b.wy, c.wy });
    if (kind == ScytheAtlas && (lo < -5.f || hi > 1.f))
        return false;
    const float ux = b.wx - a.wx, uy = b.wy - a.wy, uz = b.wz - a.wz;
    const float vx = c.wx - a.wx, vy = c.wy - a.wy, vz = c.wz - a.wz;
    const float x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
    return y * y > .0001f && x * x + z * z < .08f * y * y;
}

struct Capture {
    FieldWater::Batch batch;
    FieldWater::Batch buildings, runoff;
    FieldRain::Eaves eaves;
    bool sceneLighting = false;
    bool explicitReceivers = false, groundEnabled = true, buildingsEnabled = true;
    static constexpr size_t MaxBuildingTriangles=8192;
    bool ExtendedBuildings() const {
        return explicitReceivers && (buildingsEnabled || sceneLighting);
    }
    // Use the host exposure decision, never infer weather from a texture
    // alone. Town, Domain and ice keep their own material rules.
    bool ExposedGround() const {
        return explicitReceivers && groundEnabled && (materialMode == 0 || materialMode == 2);
    }
    unsigned MaterialFamily() const {
        return materialMode + 1u + (ExtendedBuildings() ? 8u : 0u) + (ExposedGround() ? 16u : 0u);
    }
    bool IsBuilding(unsigned material) const { return material==WallFilm || material==RoofFilm; }
    bool EnabledReceiver(unsigned material) const {
        if (!material) return false;
        if (!explicitReceivers) return true;
        const bool lit = sceneLighting && HasLights();
        return IsBuilding(material) ? (lit || (buildingsEnabled && batch.params.wetness[0] > 0.f)) &&
                                          buildings.vertices.size() < MaxBuildingTriangles * 3
                                    : (lit || groundEnabled) && batch.vertices.size() < FieldWater::MaxWetTriangles * 3;
    }
    bool open = false, closed = false, clockTown = false, hasFloor = false, hasCamera = false;
    unsigned materialMode = 0;
    float floor = 0;
    std::array<uint8_t,4> lightFields{};
    std::array<float, 16> projection{};
    // The wet pass ends on OPA before the translucent water lists run.
    // Retain only this frame's precipitation, never the player's contacts.
    float frameRain = 0.f, frameRainSeconds = 0.f;
    void CopyRain(FieldWater::Batch& dst) const {
        if (dst.active && !dst.ice)
            dst.params.wetness[1] = frameRain;
    }
    void Reset() {
        frameRain = 0.f;
        frameRainSeconds = 0.f;
        ResetScope();
    }
    void ResetScope() {
        open = closed = clockTown = hasFloor = hasCamera = false;
        materialMode = 0;
        sceneLighting = false;
        explicitReceivers = false;
        groundEnabled = buildingsEnabled = true;
        buildings.Reset(); runoff.Reset(); eaves.Reset();
        lightFields.fill(0);
        batch.Reset();
        batch.params = {};
    }
    void Begin(uint16_t amounts, uint32_t tick) {
        Reset();
        open = true;
        batch.seconds = float(tick % 240000u) * .05f;
        batch.reflect = true;
        batch.light = 1;
        batch.lightMode = false;
        batch.params.wetness[0] = float(amounts & 255) / 255.f;
        frameRain = float(amounts >> 8) / 255.f;
        frameRainSeconds = batch.seconds;
        batch.params.wetness[1] = frameRain;
    }
    void Floor(unsigned mode, int32_t value) {
        const unsigned strike = (mode & FIELD_STORM_MASK) >> FIELD_STORM_SHIFT;
        const bool lighting = (mode & FIELD_SCENE_LIGHT) != 0;
        mode &= ~(FIELD_STORM_MASK | FIELD_SCENE_LIGHT);
        if (!open || hasCamera || (mode & 255u) > 6 || (mode & ~0x7ffu) || value < -32767 || value > 32767) return;
        materialMode = mode & 255u;
        batch.light = 1.f + float(strike) / 31.f;
        explicitReceivers = (materialMode < 4 || materialMode == 6) && (mode & FIELD_WET_EXPLICIT);
        sceneLighting = lighting && explicitReceivers;
        groundEnabled = !explicitReceivers || (mode & FIELD_WET_GROUND);
        buildingsEnabled = !explicitReceivers || (mode & FIELD_WET_BUILDINGS);
        clockTown = materialMode == 1 || materialMode == 3;
        floor = float(value);
        hasFloor = true;
    }
    void Light(unsigned field, unsigned slot, uint32_t value) {
        if ((!open && !closed) || slot >= 4 || field < 14 || field > 16) return;
        float* p = batch.params.lightPosition[slot];
        float* c = batch.params.lightColor[slot];
        if (field == 14) {
            p[0] = float(int16_t(value >> 16)) / 60.f;
            p[2] = float(int16_t(value)) / 60.f;
        } else if (field == 15) {
            p[1] = -float(int16_t(value >> 16)) / 60.f;
            p[3] = float(uint16_t(value)) / 60.f;
        } else {
            c[0] = float((value >> 16) & 255) / 255.f;
            c[1] = float((value >> 8) & 255) / 255.f;
            c[2] = float(value & 255) / 255.f;
        }
        lightFields[slot] |= uint8_t(1 << (field - 14));
    }
    // Two independent foot contacts use only previously reserved uniform
    // components; RGB, lamp radii, and the fixed backend ABI are unchanged.
    void Contact(uint16_t flags, uint32_t packed) {
        if (!open || flags > 0x10du || (flags & 255u) >= 14u) return;
        const float x = float(int16_t(packed >> 16)) / 60.f;
        const float z = -float(int16_t(packed)) / 60.f;
        const float age = 1.f + float(flags & 255u) * .05f;
        if (flags & 256u) {
            batch.params.lightColor[1][3] = x;
            batch.params.lightColor[2][3] = z;
            batch.params.lightColor[3][3] = age;
        } else {
            batch.params.wetness[2] = x;
            batch.params.wetness[3] = z;
            batch.params.lightColor[0][3] = age;
        }
    }
    // Encode signed ground height plus the existing 0..13 age ticks exactly
    // in one float (under 2^21). No backend uniform ABI expansion.
    void ContactHeight(unsigned slot, int32_t height) {
        if (!open || slot>=2 || height < -32767 || height > 32767) return;
        float& age=batch.params.lightColor[slot ? 3 : 0][3];
        if (!(age>=1.f && age<=1.651f)) return;
        const unsigned ticks=unsigned(std::lround((age-1.f)*20.f));
        age=float((height+32770)*16 + int(ticks)+1);
    }
    bool HasLights() const {
        for (unsigned i=0;i<4;++i)
            if (lightFields[i] == 7 && batch.params.lightPosition[i][3] > 0 &&
                (batch.params.lightColor[i][0]+batch.params.lightColor[i][1]+batch.params.lightColor[i][2]) > 0) return true;
        return false;
    }
    bool WantsSurface() const {
        return open && hasFloor && (batch.params.wetness[0] > 0 || HasLights()) &&
               (batch.vertices.size() < FieldWater::MaxWetTriangles * 3 ||
                (ExtendedBuildings() && buildings.vertices.size() < MaxBuildingTriangles * 3));
    }
    // Stack-local to one submitted triangle. Never retain a classification
    // across materials, views, scissor changes or adjacent triangles.
    struct Receiver {
        unsigned kind = 0;
        std::array<float,4> normal{};
    };
    template <typename V> bool Eligible(const V& a,const V& b,const V& c,unsigned material,
                                        Receiver* result = nullptr) const {
        if (result) result->kind = 0;
        if (!material || !WantsSurface()) return false;
        auto valid = [](const V& v) {
            return std::isfinite(v.wx) && std::isfinite(v.wy) && std::isfinite(v.wz) &&
                   std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::isfinite(v.w);
        };
        if (!valid(a) || !valid(b) || !valid(c)) return false;
        float lo = std::min({a.wy,b.wy,c.wy}), hi = std::max({a.wy,b.wy,c.wy});
        if (materialMode==4) {
            // R2 replaces the scrolling arena (room_3DL_0030E0) with a shared
            // atlas. The sheet is at -4, with a narrow crossing and rim at 0.
            if (material == ScytheAtlas) {
                if (!((lo >= -4.25f && hi <= -3.75f) || (lo >= -.25f && hi <= .25f)))
                    return false;
            } else if (material != 6u)
                return false;
            const float ux=b.wx-a.wx,uy=b.wy-a.wy,uz=b.wz-a.wz;
            const float vx=c.wx-a.wx,vy=c.wy-a.wy,vz=c.wz-a.wz;
            const float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
            const float area=nx*nx+ny*ny+nz*nz;
            return std::isfinite(area) && area > .0001f && (material != ScytheAtlas || ny * ny >= .999f * area);
        }
        if (materialMode==5 && material==8u) {
            // Scene-scoped and explicitly named: no player-height band.
            // Walking the stairs must not switch the distant stone film on
            // and off. Winding-independent slope classification happens in Add.
            const float ux=b.wx-a.wx,uy=b.wy-a.wy,uz=b.wz-a.wz;
            const float vx=c.wx-a.wx,vy=c.wy-a.wy,vz=c.wz-a.wz;
            const float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
            const float area=nx*nx+ny*ny+nz*nz;
            return std::isfinite(area) && area>.0001f;
        }
        if ((materialMode==5 || materialMode==6) &&
            !(materialMode==6 && ExtendedBuildings() && IsBuilding(material))) {
            if (material!=7u || lo > floor+450.f || hi < floor-400.f) return false;
            const float ux=b.wx-a.wx,uy=b.wy-a.wy,uz=b.wz-a.wz;
            const float vx=c.wx-a.wx,vy=c.wy-a.wy,vz=c.wz-a.wz;
            const float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
            const float lateral=nx*nx+nz*nz;
            // Winding varies between native and authored room meshes.
            // Near-level ground must be in the local floor band and below
            // the view (checked in Add); clearly vertical rock is separate.
            return std::isfinite(lateral+ny*ny) &&
                   (lateral>4.f*ny*ny ? lateral>.0001f :
                    ny*ny>.0001f && lateral<=.12f*ny*ny && hi<=floor+120.f);
        }
        const unsigned kind = ExteriorReceiver(a,b,c,material,result ? &result->normal : nullptr);
        if (result) result->kind = kind;
        return EnabledReceiver(kind);
    }
    // Return a replay class using the native world-space normal (Y is up).
    // Winding is not consistent across room/HD meshes, so use its squared
    // component for slope. Architectural faces are not player-height culled.
    template <typename V>
    unsigned ExteriorReceiver(const V& a, const V& b, const V& c, unsigned material,
                              std::array<float, 4>* normal = nullptr) const {
        const float ux = b.wx - a.wx, uy = b.wy - a.wy, uz = b.wz - a.wz;
        const float vx = c.wx - a.wx, vy = c.wy - a.wy, vz = c.wz - a.wz;
        const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        const float area = nx * nx + ny * ny + nz * nz;
        if (!std::isfinite(area) || area <= .0001f)
            return 0;
        if (normal)
            *normal = { nx, ny, nz, area };
        const float slope2 = ny * ny / area;
        const float lo = std::min({ a.wy, b.wy, c.wy }), hi = std::max({ a.wy, b.wy, c.wy });
        const float band = clockTown ? 135.f : 450.f;
        const bool nearFloor =
            lo <= floor + band && hi >= floor - band && (!clockTown || (hi <= floor + 90.f && lo >= floor - 135.f));
        if (material == WallFilm || material == RoofFilm)
            return material;
        if (material == BuildingUnknown && !explicitReceivers) return 0;
        // Generic exterior wood must never become a ground receiver. An
        // elevated angled wood face is a roof even inside the legacy floor band.
        if ((material == BuildingUnknown || (material == OutdoorUnknown && ExposedGround())) && lo > floor + 90.f &&
            slope2 >= .04f && slope2 < .99f)
            return RoofFilm;
        // Broad Market floor band also contains elevated pitched rooftops.
        // Only redirect steeply elevated masonry when the new option is on.
        if (explicitReceivers && buildingsEnabled && material == 2u &&
            lo > floor + 180.f && slope2 >= .04f && slope2 < .85f)
            return RoofFilm;
        if (slope2 >= .49f && nearFloor)
            return material == BuildingUnknown ? 0u : material == OutdoorUnknown ? 3u : material;
        // Grass and explicitly porous ground never become shiny walls.
        if (material != 2u && material != OutdoorUnknown && material != BuildingUnknown)
            return 0;
        if (slope2 < .04f)
            return WallFilm;
        // A sloped elevated roof can be well above the player. Do not
        // guess that a distant level platform/ceiling is a roof.
        if (slope2 < .49f || (lo > floor + 90.f && slope2 < .99f))
            return RoofFilm;
        return 0;
    }
    template <typename M,typename R,typename C>
    bool Camera(const M& p,float aspect,const R& view,const C& fog) {
        if (!open) return false;
        if (hasCamera) {
            for (unsigned i=0;i<4;++i) for (unsigned j=0;j<4;++j)
                if (projection[i*4+j]!=p[i][j]) return false;
            return Viewport(view);
        }
        if (!batch.Camera(p,aspect,view,fog)) return false;
        for (unsigned i=0;i<4;++i) for (unsigned j=0;j<4;++j) projection[i*4+j]=p[i][j];
        // Keep the wet replay tag strictly inside (1.5, 2.5). Exactly
        // representable fractions carry the independent wet receiver mask.
        batch.params.fog[3] = sceneLighting && HasLights()
                                  ? 2.25f + (groundEnabled ? .0625f : 0.f) + (buildingsEnabled ? .125f : 0.f)
                                  : 2.f;
        hasCamera=true;
        return true;
    }
    template <typename R> bool Viewport(const R& view) const {
        return hasCamera && batch.params.viewport[0]==view.x && batch.params.viewport[1]==view.y &&
               batch.params.viewport[2]==view.width && batch.params.viewport[3]==view.height;
    }
    bool WantsEaves() const {
        return open && explicitReceivers && buildingsEnabled && hasFloor && (materialMode < 4 || materialMode == 6) &&
               batch.params.wetness[0] > .09f && batch.params.wetness[1] > .06f &&
               eaves.edges.size() + 3 <= FieldRain::Eaves::MaxEdges;
    }
    template <typename V>
    void RecordEave(const V& a, const V& b, const V& c, unsigned material, bool invertY, bool d3d,
                    const FieldWater::ReceiverScissor& scissor, const Receiver* surface = nullptr) {
        if (!WantsEaves() || !hasCamera || scissor.width<=0 || scissor.height<=0 ||
            std::min({a.wy,b.wy,c.wy})<=floor+90.f) return;
        Receiver local;
        if (!surface) {
            local.kind = ExteriorReceiver(a,b,c,material,&local.normal);
            surface = &local;
        }
        const auto& normal = surface->normal;
        if (surface->kind==RoofFilm &&
            normal[1]*normal[1]>.04f*normal[3] && normal[1]*normal[1]<.99f*normal[3])
            eaves.Add(a,b,c,scissor,invertY,d3d);
    }
    template <typename V>
    void Add(const V& a,const V& b,const V& c,unsigned material,bool invertY,bool d3d,
             const FieldWater::ReceiverScissor& scissor = {}, const Receiver* surface = nullptr) {
        if (!hasCamera) return;
        if (!explicitReceivers && batch.vertices.size()+3 > FieldWater::MaxWetTriangles*3) return;
        if (materialMode < 4 || (materialMode == 6 && ExtendedBuildings() && IsBuilding(material))) {
            Receiver local;
            if (!surface) {
                local.kind = ExteriorReceiver(a,b,c,material,&local.normal);
                surface = &local;
            }
            material = surface->kind;
            if (!EnabledReceiver(material))
                return;
            // Capture the sloped upper roof boundary before rejecting a
            // back-facing roof film. Drips can be visible from below.
            if (material==RoofFilm) RecordEave(a,b,c,material,invertY,d3d,scissor,surface);
            // Reject the underside of tilted/near-horizontal receivers, not
            // an entire roof just because it is higher than the camera.
            // Orient the geometric normal upwards, independent of winding.
            // Vertical walls can be viewed from either side in exterior scope.
            const auto [nx, ny, nz, area] = surface->normal;
            if (ny * ny >= .04f * area) {
                const float dx = batch.params.eyeTime[0] * 60.f - a.wx;
                const float dy = batch.params.eyeTime[2] * 60.f - a.wy;
                const float dz = -batch.params.eyeTime[1] * 60.f - a.wz;
                if ((nx * dx + ny * dy + nz * dz) * (ny < 0.f ? -1.f : 1.f) <= 0.f)
                    return;
            }
        }
        if (material==7u || material==8u) {
            const float ux=b.wx-a.wx,uy=b.wy-a.wy,uz=b.wz-a.wz;
            const float vx=c.wx-a.wx,vy=c.wy-a.wy,vz=c.wz-a.wz;
            const float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
            // Test the camera against the actual ramp plane. Comparing the
            // camera height to each triangle's centroid splits long stairs.
            const float side = nx * (batch.params.eyeTime[0] * 60.f - a.wx) +
                               ny * (batch.params.eyeTime[2] * 60.f - a.wy) +
                               nz * (-batch.params.eyeTime[1] * 60.f - a.wz);
            const bool top =
                materialMode == 5 ? side * ny > 0.f : batch.params.eyeTime[2] * 60.f > (a.wy + b.wy + c.wy) / 3.f;
            if (material==8u) {
                // A walkable ramp takes the wet-ground shader but puddles
                // remain restricted to near-horizontal normals by the shader.
                // Ceiling undersides and rock walls get film only, never pools.
                material=top && nx*nx+nz*nz<=.54f*ny*ny ? 8u : 9u;
            } else if (nx*nx+nz*nz<=.12f*ny*ny) {
                if (!top) return;
                // Native stone fallback shares the authored Domain film.
                material = materialMode == 5 ? 8u : 2u;
            } else if (materialMode == 5) {
                material = 9u;
            }
        }
        if (materialMode == 4 && material == ScytheAtlas)
            material = 6u;
        auto& target = explicitReceivers && IsBuilding(material) ? buildings : batch;
        if (target.vertices.size()+3 > (IsBuilding(material) && explicitReceivers ? MaxBuildingTriangles :
                                         FieldWater::MaxWetTriangles)*3) return;
        size_t first=target.vertices.size();
        target.Add(a,invertY,d3d,float(material));
        target.Add(b,invertY,d3d,float(material));
        target.Add(c,invertY,d3d,float(material));
        if (&target==&buildings) target.RecordReceiverScissor(first,scissor);
    }
    void End() { closed=open; open=false; }
    bool Ready() {
        if (!closed || !hasCamera) return false;
        // Ground and ice keep their accepted budget. Architecture occupies
        // only the remaining receiver capacity, with its own small ceiling.
        const size_t count=std::min(buildings.vertices.size(),FieldWater::MaxWetTriangles*3-batch.vertices.size());
        if(count) {
            const size_t first=batch.vertices.size();
            batch.vertices.insert(batch.vertices.end(),buildings.vertices.begin(),buildings.vertices.begin()+count);
            for(auto range:buildings.receiverRanges) {
                if(range.first>=count) break;
                range.count=std::min(range.count,count-range.first); range.first+=first;
                batch.receiverRanges.push_back(range);
            }
        }
        buildings.Reset();
        for (unsigned i=0;i<4;++i) if (lightFields[i]!=7) batch.params.lightPosition[i][3]=0;
        return !batch.vertices.empty() && (batch.params.wetness[0]>0 || HasLights());
    }
    bool RunoffReady() {
        if(!closed || !hasCamera || !explicitReceivers || !buildingsEnabled) return false;
        eaves.Build(batch.params,runoff);
        return !runoff.vertices.empty();
    }
};
} // namespace Fast::FieldWetness
