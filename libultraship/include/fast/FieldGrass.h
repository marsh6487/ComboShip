#pragma once

#include "fast/FieldSurfaceMaterial.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <type_traits>
#include <vector>

namespace Fast::FieldGrass {

// MM uses the reviewed seasonal ground identities, not every recolored plant.
// Keep alpha/detail/canopy textures out; only the native room pass may capture.
inline bool MMGround(std::string_view path) {
    // These shared native turf tiles are bound as TEXEL0/TEXEL1 on the
    // actual swamp, forest and ranch terrain. They are not scene-local IDs.
    constexpr std::string_view sharedTurf[] = {
        "misc/scene_texture_06/scene_texture_06_Tex_001C60",
        "misc/scene_texture_06/scene_texture_06_Tex_002460",
        "misc/scene_texture_06/scene_texture_06_Tex_004460",
        "misc/scene_texture_06/scene_texture_06_Tex_004C60",
        "misc/scene_texture_08/scene_texture_08_Tex_001000",
        "misc/scene_texture_08/scene_texture_08_Tex_004800",
    };
    if (std::find(std::begin(sharedTurf), std::end(sharedTurf), path) != std::end(sharedTurf))
        return true;
    if (!path.starts_with("scenes/nonmq/")) return false;
    path.remove_prefix(13);
    const size_t slash=path.find('/');
    if (slash==path.npos) return false;
    auto scene=path.substr(0,slash), leaf=path.substr(slash+1);
    if (scene.ends_with("_scene")) scene.remove_suffix(6);
    if (!leaf.starts_with(scene)) return false;
    auto suffix=leaf.substr(scene.size());
    if (!suffix.starts_with("Tex_") && !suffix.starts_with("_room_")) return false;
    constexpr std::string_view turf[] = {
        "Z2_00KEIKOKUTex_01BE50",
        "Z2_00KEIKOKUTex_01C650",
        "Z2_00KEIKOKUTex_01DE50",
        "Z2_00KEIKOKUTex_027050",
        "Z2_00KEIKOKUTex_02C050",
        "Z2_10YUKIYAMANOMURA2_room_00Tex_0101C8",
        "Z2_10YUKIYAMANOMURA2_room_00Tex_0109C8",
        "Z2_17SETUGEN2Tex_004DD0",
        "Z2_17SETUGEN2Tex_0055D0",
        "Z2_20SICHITAI_room_00Tex_0137B8",
        "Z2_20SICHITAI2Tex_00C8F0",
        "Z2_20SICHITAI2_room_00Tex_013628",
        "Z2_20SICHITAI2_room_01Tex_00DB48",
        "Z2_22DEKUCITYTex_009020",
        "Z2_22DEKUCITYTex_00A020",
        "Z2_22DEKUCITYTex_00A420",
        "Z2_22DEKUCITYTex_00AC20",
        "Z2_24KEMONOMITITex_002F30",
        "Z2_26SARUNOMORITex_00A9C0",
        "Z2_30GYOSONTex_00DD30",
        "Z2_30GYOSONTex_00E530",
        "Z2_31MISAKITex_00D550",
        "Z2_35TAKITex_00CCC0",
        "Z2_ALLEYTex_0050E0",
        "Z2_ALLEYTex_0058E0",
        "Z2_BACKTOWNTex_005A40",
        "Z2_BACKTOWNTex_006240",
        "Z2_BACKTOWNTex_00C1E0",
        "Z2_BACKTOWNTex_00CDE0",
        "Z2_F01Tex_00A540",
        "Z2_F01Tex_00BD40",
        "Z2_F01Tex_00ED40",
        "Z2_F01Tex_00F540",
        "Z2_F01Tex_0144C0",
        "Z2_F01Tex_01BA00",
        "Z2_IKANA_room_00Tex_014440",
        "Z2_IKANA_room_00Tex_014C40",
        "Z2_IKANA_room_04Tex_0032C8",
        "Z2_IKANA_room_04Tex_003AC8",
        "Z2_IKANAMAETex_002850",
        "Z2_IKANAMAETex_006050",
        "Z2_ROMANYMAETex_001EB0",
    };
    return std::find(std::begin(turf),std::end(turf),leaf)!=std::end(turf);
}

// Match complete turf textures in the nine enabled OoT scenes. In particular
// exclude the mixed dirt edges, masonry, roads, roofs and canopy atlases.
inline bool IsGround(std::string_view path, bool mm=false) {
    if (path.starts_with("__OTR__")) path.remove_prefix(7);
    if (path.starts_with("@oot:")) {
        if (mm) return false;
        path.remove_prefix(5);
    } else if (path.starts_with("@mm:")) {
        if (!mm) return false;
        path.remove_prefix(4);
    }
    if (path.starts_with("alt/")) path.remove_prefix(4);
    if (mm) return MMGround(path);
    if (path == "custom/prelude/spot00_scene/s00_yuka_04_85D00" ||
        path == "custom/prelude/spot01_scene/recipe8_tex0" ||
        path == "custom/skiejer_forest/textures/lw_yuka_02_39C00" ||
        path == "custom/skiejer_forest/textures/lw_yuka_03_44400") return true;
    if (!path.starts_with("scenes/shared/spot")) return false;
    path.remove_prefix(std::string_view("scenes/shared/spot").size());
    if (path.starts_with("00_scene/")) {
        path.remove_prefix(9);
        return path == "s00_yuka_01_78B00___Copie" || path == "s00_yuka_04_85D00" ||
               path == "spot00_sceneTex_01B398" || path == "spot00_sceneTex_01AB98";
    }
    return path == "01_scene/s01_yuka_01_78900" || path == "01_scene/spot01_sceneTex_00AA50" ||
           path == "01_scene/spot01_sceneTex_018B50" || path == "01_scene/spot01_sceneTex_019350" ||
           path == "02_scene/s2_yuka_01_58B00" || path == "02_scene/spot02_room_1Tex_00E308" ||
           path == "03_scene/s03_yuka_01_24A80" ||
           path == "03_scene/spot03_sceneTex_009D58" || path == "03_scene/spot03_sceneTex_00A558" ||
           path == "04_scene/s04_yuka_01r_46800" || path == "04_scene/s04_yuka_01r_46800___Copie" ||
           path == "04_scene/spot04_sceneTex_00FE18" || path == "04_scene/spot04_sceneTex_010618" ||
           path == "05_scene/sp5_yuka_01_62180" || path == "05_scene/spot05_sceneTex_012360" ||
           path == "05_scene/spot05_sceneTex_014360" ||
           path == "06_scene/s06_yuka_01_60F80" || path == "06_scene/s06_yama_01_55780" ||
           path == "06_scene/spot06_sceneTex_0184B8" || path == "06_scene/spot06_sceneTex_018CB8" ||
           path == "10_scene/s10_yuka_01r_AD00" ||
           path == "10_scene/spot10_sceneTex_00EA30" || path == "10_scene/spot10_sceneTex_00FC30" ||
           path == "20_scene/s20_yuka_01_67300" || path == "20_scene/s20_yuka_02_71B00" ||
           path == "20_scene/spot20_sceneTex_00D1E0" || path == "20_scene/spot20_sceneTex_00D9E0";
}

// Woods of Mystery binds this tile to both the floor (upward) and
// the underside of its high canopy (downward). Only the floor grows grass.
inline bool MMSharedCanopyTile(std::string_view path) {
    if (path.starts_with("__OTR__")) path.remove_prefix(7);
    if (path.starts_with("@mm:")) path.remove_prefix(4);
    if (path.starts_with("alt/")) path.remove_prefix(4);
    return path == "misc/scene_texture_06/scene_texture_06_Tex_002460";
}
template <typename V>
inline bool UpwardGround(const V& a, const V& b, const V& c) {
    return (b.wz - a.wz) * (c.wx - a.wx) - (b.wx - a.wx) * (c.wz - a.wz) > 0.f;
}

// Authored Kokiri road includes separate alpha-blended dirt decals over the turf.
// Normalize the same resource aliases as IsGround; never match another scene.
inline bool IsKokiriRoad(std::string_view path) {
    if (path.starts_with("__OTR__")) path.remove_prefix(7);
    if (path.starts_with("@oot:")) path.remove_prefix(5);
    if (path.starts_with("alt/")) path.remove_prefix(4);
    constexpr std::string_view prefix = "scenes/shared/spot04_scene/";
    if (!path.starts_with(prefix)) return false;
    path.remove_prefix(prefix.size());
    return path == "s04_01_road_01r_5400" || path == "spot04_sceneTex_00F218" ||
           path == "spot04_room_0Tex_019290" || path == "spot04_room_0Tex_019A90" ||
           path == "spot04_room_1Tex_007D78";
}

// Opaque non-turf room surfaces can cover a grass underlay. This is
// only consulted inside the native room bracket, with real depth writes.
// Numeric texture IDs are valid here: geometry determines the footprint.
inline bool IsGroundCover(std::string_view path, bool mm) {
    if (path.starts_with("__OTR__")) path.remove_prefix(7);
    if (path.starts_with("@oot:")) {
        if (mm) return false;
        path.remove_prefix(5);
    } else if (path.starts_with("@mm:")) {
        if (!mm) return false;
        path.remove_prefix(4);
    }
    if (path.starts_with("alt/")) path.remove_prefix(4);
    if (IsGround(path, mm)) return false;
    // Shared dirt and stone on Milk Road and Road to Southern Swamp
    // must still mask a turf underlay. Never grow blades on these.
    const bool sharedRoad = path == "misc/scene_texture_08/scene_texture_08_Tex_000000" ||
                            path == "misc/scene_texture_08/scene_texture_08_Tex_000800" ||
                            path == "misc/scene_texture_08/scene_texture_08_Tex_003000" ||
                            path == "misc/scene_texture_08/scene_texture_08_Tex_003400" ||
                            path == "misc/scene_texture_08/scene_texture_08_Tex_004000";
    return mm ? (path.starts_with("scenes/nonmq/Z2_") || sharedRoad) :
        (path.starts_with("scenes/shared/spot") || path.starts_with("custom/prelude/spot"));
}

// World axes are unchanged. One local unit is 60 game units, as in the preview.
struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V b) const { return { x + b.x, y + b.y, z + b.z }; }
    V operator-(V b) const { return { x - b.x, y - b.y, z - b.z }; }
    V operator*(float k) const { return { x * k, y * k, z * k }; }
};
inline float Dot(V a, V b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline float Sq(V a) { return Dot(a,a); }
inline V Unit(V a) { return a * (1.f / std::sqrt(std::max(1.e-10f, Sq(a)))); }
inline float Sat(float a) { return std::clamp(a, 0.f, 1.f); }
inline V Mix(V a, V b, float t) { return a + (b-a)*t; }
inline float Smooth(float a) { a = Sat(a); return a*a*(3-2*a); }
inline float Square(float a) { return a*a; }
struct Vertex { V p, color; };
struct Camera { V right, up, forward; float tanX, tanY; };
struct Sample {
    V eye, player, feet[2];
    uint32_t tick = 0;
};
struct Settings {
    int density = 2, distance = 14, season = 0;
    bool paused = false;
    float light = 1;
    int distant = 0; // 0=R2, 1=light distant cover, 2=dense cover
    bool livingForest = false;
};

struct Plane {
    V p;
    float ux, uz, vx, vz, slopeX, slopeZ;
    bool Contains(float x, float z) const {
        float u = (x-p.x)*ux + (z-p.z)*uz;
        float v = (x-p.x)*vx + (z-p.z)*vz;
        return u >= -0.00001f && v >= -0.00001f && u+v <= 1.00001f;
    }
    float Y(float x, float z) const { return p.y + (x-p.x)*slopeX + (z-p.z)*slopeZ; }
};

// Rebuild only the nearby tile lists from this replay's submitted triangles.
// Cached arrays retain capacity, never any game or resource pointers.
template <int Radius, int CellSize = 1, bool SplitHeight = false> class GroundGrid {
    static constexpr int Width = Radius*2+1;
    static constexpr size_t MaxEntries = 32768;
    struct Entry { uint32_t plane; int next; };
    // Kokiri bridge planks and fencing can share a tile with many grass
    // clumps. Keep an accelerated list for height queries at the player's
    // feet. Cross-level queries always retain the full list.
    struct HeightEntry {
        // There are at most 32768 entries and 49 x 49 cover cells.
        uint16_t plane, cell;
        int next, nextAtFeet;
        uint32_t previousBands;
    };
    std::array<int, SplitHeight ? Width * Width : 1> atFeet{};
    // Canopies, elevated paths and roofs overlap the same ground cells.
    // A coarse height mask rejects only empty bands, before walking the
    // full chain for a root and both edges of every blade.
    std::array<uint32_t, SplitHeight ? Width * Width : 1> occupied{};
    float footY = 0.f;
    int Band(float height) const {
        return std::clamp(int(std::floor((height - footY) * 2.f)) + 16, 0, 31);
    }
    std::array<int,Width*Width> first{};
    std::vector<std::conditional_t<SplitHeight, HeightEntry, Entry>> entries;
    std::vector<Plane> planes;
    int ox = 0, oz = 0, range = 0;

  public:
    // Each accepted plane contributes at least one entry. Reserve both
    // hard limits once at renderer construction, never on a room change.
    GroundGrid() {
        static_assert(Width * Width <= 65536);
        entries.reserve(MaxEntries);
        planes.reserve(MaxEntries);
    }

    uint16_t EntryCount() const { return uint16_t(entries.size()); }

    // Undo only the discarded suffix, in reverse insertion order. A checkpoint
    // always ends on a triangle boundary, including the final capped triangle.
    void Truncate(uint16_t keep) {
        static_assert(SplitHeight);
        while (entries.size() > keep) {
            const auto& e = entries.back();
            first[e.cell] = e.next;
            atFeet[e.cell] = e.nextAtFeet;
            occupied[e.cell] = e.previousBands;
            entries.pop_back();
        }
        planes.resize(entries.empty() ? 0 : size_t(entries.back().plane) + 1);
    }

    void Begin(V eye, int distance, float playerY = 0.f) {
        if constexpr (SplitHeight) {
            footY = playerY;
            atFeet.fill(-1);
            occupied.fill(0);
        }
        ox = int(std::floor(eye.x/CellSize));
        oz = int(std::floor(eye.z/CellSize));
        range = std::min((distance+CellSize-1)/CellSize+1, Radius);
        first.fill(-1);
        entries.clear();
        planes.clear();
    }
    void Add(V a, V b, V c) {
        if (entries.size() >= MaxEntries) return;
        // Same half-open cells as the floor/clamp bounds below. Off-grid
        // scenery needs neither slope division nor a plane record.
        const float x0 = float((ox - range) * CellSize), x1 = float((ox + range + 1) * CellSize);
        const float z0 = float((oz - range) * CellSize), z1 = float((oz + range + 1) * CellSize);
        if ((a.x < x0 && b.x < x0 && c.x < x0) || (a.x >= x1 && b.x >= x1 && c.x >= x1) ||
            (a.z < z0 && b.z < z0 && c.z < z0) || (a.z >= z1 && b.z >= z1 && c.z >= z1)) return;
        if (!(Sq(a)<1.e8f && Sq(b)<1.e8f && Sq(c)<1.e8f)) return;
        V u=b-a, v=c-a;
        float det=u.x*v.z-u.z*v.x;
        if (std::abs(det)<1.e-6f) return;
        Plane p{a, v.z/det, -v.x/det, -u.z/det, u.x/det, 0, 0};
        p.slopeX = p.ux*u.y+p.vx*v.y;
        p.slopeZ = p.uz*u.y+p.vz*v.y;
        if (Square(p.slopeX)+Square(p.slopeZ) > .82f) return;
        int left = std::max(-range, int(std::floor(std::min({a.x,b.x,c.x})/CellSize))-ox);
        int right = std::min(range, int(std::floor(std::max({a.x,b.x,c.x})/CellSize))-ox);
        int top = std::max(-range, int(std::floor(std::min({a.z,b.z,c.z})/CellSize))-oz);
        int bottom = std::min(range, int(std::floor(std::max({a.z,b.z,c.z})/CellSize))-oz);
        if (left>right || top>bottom) return;
        // Store each world triangle plane once, even when it spans hundreds of tiles.
        const uint32_t planeIndex=uint32_t(planes.size());
        planes.push_back(p);
        // Only the interval [footY-.5,footY+.5] is queried from this
        // list. Pad for the barycentric edge tolerance and roundoff.
        const bool nearFeet =
            SplitHeight && std::min({ a.y, b.y, c.y }) <= footY + .56f && std::max({ a.y, b.y, c.y }) >= footY - .56f;
        uint32_t bands = 0;
        if constexpr (SplitHeight) {
            // Pad .22 for paving tolerance plus .08 for roundoff. The outer bands also include
            // everything beyond the grid's central sixteen units.
            const int lo = Band(std::min({ a.y, b.y, c.y }) - .30f);
            const int hi = Band(std::max({ a.y, b.y, c.y }) + .30f);
            bands = (~0u << lo) & (~0u >> (31 - hi));
        }
        for (int j=top; j<=bottom; ++j) {
            for (int i=left; i<=right; ++i) {
                if (entries.size()>=MaxEntries) return;
                const int cell = (j + Radius) * Width + i + Radius;
                int& head = first[cell];
                if constexpr (SplitHeight) {
                    entries.push_back({ uint16_t(planeIndex), uint16_t(cell), head, atFeet[cell], occupied[cell] });
                    occupied[cell] |= bands;
                    if (nearFeet)
                        atFeet[cell] = int(entries.size()) - 1;
                } else {
                    entries.push_back({ planeIndex, head });
                }
                head=int(entries.size())-1;
            }
        }
    }
    // A unit square plus slope, blade height and bend fit in this
    // conservative sphere. Reject a tile only if all its planes miss.
    bool Visible(int head, V cell, V eye, const Camera& camera) const {
        int tested=0;
        for (int i=head;i>=0 && ++tested<=32;i=entries[i].next) {
            const auto& plane=planes[entries[i].plane];
            cell.y=plane.Y(cell.x+eye.x,cell.z+eye.z)-eye.y;
            float d=Dot(cell,camera.forward);
            constexpr float pad=1.5f*CellSize;
            if (d>=-pad && std::abs(Dot(cell,camera.right))<=(d+pad)*camera.tanX+pad &&
                std::abs(Dot(cell,camera.up))<=(d+pad)*camera.tanY+pad) return true;
        }
        return false;
    }
    const Plane& NextPlane(int& head) const {
        const auto& e = entries[head];
        head = e.next;
        return planes[e.plane];
    }
    const Plane* At(int head, float x, float z) const {
        const Plane* result=nullptr;
        float highest=0.f;
        int tested=0;
        for (int i=head; i>=0 && ++tested<=32; i=entries[i].next) {
            const auto& p=planes[entries[i].plane];
            if (!p.Contains(x,z)) continue;
            const float y=p.Y(x,z);
            if (!result || y>highest) { result=&p; highest=y; }
        }
        return result;
    }
    // A near grass clump and its edges remain inside a one-unit apron
    // around the root tile. The furthest root offset is .377 and the
    // maximum edge width is under .21. Slope is bounded by sqrt(.82),
    // so two extra half-unit bands cover the full vertical displacement.
    uint32_t CoverBands(int ix, int iz) const {
        static_assert(SplitHeight && CellSize == 2);
        const int left = int(std::floor((ix - 1.f) * .5f)) - ox;
        const int top = int(std::floor((iz - 1.f) * .5f)) - oz;
        uint32_t bits = 0;
        for (int j = top; j <= top + 1; ++j)
            for (int i = left; i <= left + 1; ++i)
                if (std::abs(i) <= range && std::abs(j) <= range)
                    bits |= occupied[(j + Radius) * Width + i + Radius];
        return bits | (bits << 1) | (bits << 2) | (bits >> 1) | (bits >> 2);
    }
    bool CanCover(uint32_t bands, float y) const {
        return bands && (bands & (1u << Band(y)));
    }
    // Road receivers can overlap the turf geometry at nearly equal height.
    // Query the actual submitted road triangles, independent of draw order.
    bool NearHeight(V point, float tolerance) const {
        const int x=int(std::floor(point.x/CellSize))-ox, z=int(std::floor(point.z/CellSize))-oz;
        if (std::abs(x)>range || std::abs(z)>range) return false;
        const int cell = (z + Radius) * Width + x + Radius;
        if constexpr (SplitHeight) {
            if (std::abs(point.y - footY) + tolerance <= .5f) {
                for (int i = atFeet[cell]; i >= 0; i = entries[i].nextAtFeet) {
                    const auto& p = planes[entries[i].plane];
                    if (p.Contains(point.x, point.z) && std::abs(p.Y(point.x, point.z) - point.y) <= tolerance)
                        return true;
                }
                return false;
            }
            if (tolerance <= .22f && !(occupied[cell] & (1u << Band(point.y))))
                return false;
        }
        for (int i = first[cell]; i >= 0; i = entries[i].next) {
            const auto& p=planes[entries[i].plane];
            if (p.Contains(point.x,point.z) && std::abs(p.Y(point.x,point.z)-point.y)<=tolerance) return true;
        }
        return false;
    }
    template<class Fn> void Visit(Fn tile) const {
        // Nearest rings have priority even on an ultrawide camera.
        for (int r=0; r<=range; ++r) {
            for (int j=-r; j<=r; ++j) {
                int step=std::abs(j)==r ? 1 : 2*r;
                for (int i=-r; i<=r; i+=step) {
                    int head=first[(j+Radius)*Width+i+Radius];
                    if (head>=0 && !tile((ox+i)*CellSize,(oz+j)*CellSize,head)) return;
                }
            }
        }
    }
};

using Ground = GroundGrid<21>;
using DistantGround = GroundGrid<24,2>;

// Interpolated draws often submit the same paving and building surfaces many times.
// Match the exact ordered input, including rejected triangles (the grid has an
// insertion cap). Never cache a resource pointer, actor, or generated plant.
struct CoverKey {
    unsigned scene = 0;
    unsigned rooms = 0;
    uint32_t environment = 0;
    int season = 0;
    bool operator==(const CoverKey&) const = default;
};

class CoverGrid {
    CoverKey key{};
    struct Triangle {
        V a, b, c;
    };
    static_assert(sizeof(Triangle) == 9 * sizeof(float) && std::is_trivially_copyable_v<Triangle>);
    static constexpr size_t MaxCached = 16384;
    using Grid = GroundGrid<24, 2, true>;
    mutable Grid grid;
    mutable std::vector<Triangle> history;
    // Entry counts fit in 16 bits, including the 32768 cap. Keep these
    // separate so a hit only touches the packed triangle stream.
    std::vector<uint16_t> checkpoints;
    mutable size_t matched = 0;
    int cellX = 0, cellZ = 0, range = 0;
    float height = 0;
    bool streaming = false;

    // Matching input already has the right cell chains. A short stream
    // or late edit never needs to insert that prefix a second time.
    void ResolvePrefix() const {
        if (matched == history.size())
            return;
        if (matched == 0)
            grid.Begin({ float(cellX * 2), 0, float(cellZ * 2) }, range, height);
        else
            grid.Truncate(checkpoints[matched - 1]);
        history.resize(matched);
    }

  public:
    CoverGrid() : checkpoints(MaxCached) {
        history.reserve(MaxCached);
    }

    bool Begin(V eye, int distance, float playerY, bool cache, CoverKey context = {}) {
        const int x = int(std::floor(eye.x / 2)), z = int(std::floor(eye.z / 2));
        // Height is an acceleration origin only. Keep the original anchor for
        // small steps. NearHeight uses the full chain outside its safe interval.
        const bool reuse = cache && !streaming && !history.empty() && key == context && x == cellX && z == cellZ &&
                           distance == range && std::abs(playerY - height) <= .25f;
        if (!reuse) {
            key = context;
            cellX = x;
            cellZ = z;
            range = distance;
            height = playerY;
            history.clear();
            grid.Begin(eye, distance, playerY);
        }
        matched = 0;
        streaming = !cache;
        return reuse;
    }
    void Add(V a, V b, V c) {
        if (!streaming) {
            const Triangle t{ a, b, c };
            if (matched < history.size()) {
                if (std::memcmp(&t, &history[matched], sizeof(t)) == 0) {
                    ++matched;
                    return;
                }
                ResolvePrefix();
            }
            if (matched == MaxCached) {
                streaming = true;
                history.clear();
                matched = 0;
            } else {
                grid.Add(a, b, c);
                history.push_back(t);
                checkpoints[matched++] = grid.EntryCount();
                return;
            }
        }
        grid.Add(a, b, c);
    }
    bool NearHeight(V p, float tolerance) const {
        ResolvePrefix();
        return grid.NearHeight(p, tolerance);
    }
    uint32_t CoverBands(int ix, int iz) const {
        ResolvePrefix();
        return grid.CoverBands(ix, iz);
    }
    bool CanCover(uint32_t bands, float y) const {
        return grid.CanCover(bands, y);
    }
};

struct Trail {
    std::array<Sample,34> history{};
    int count=0;
    void Push(Sample s) {
        if (count && (s.tick-history[0].tick>1 || Sq(s.player-history[0].player)>2.25f ||
                      Sq(s.eye-history[0].eye)>64)) count=0;
        if (count && history[0].tick==s.tick) return;
        count=std::min(count+1,int(history.size()));
        for (int i=count-1;i>0;--i) history[i]=history[i-1];
        history[0]=s;
    }
    Sample Current(float t) const {
        Sample s=history[0];
        if (count>1) {
            const auto& prev=history[1];
            s.eye=Mix(prev.eye,s.eye,t);
            s.player=Mix(prev.player,s.player,t);
            for (int i=0;i<2;++i) s.feet[i]=Mix(prev.feet[i],s.feet[i],t);
        }
        return s;
    }
    // A short swept path follows turns. Weight the latest contact most and
    // apply one damped rebound, even when the player has already stopped.
    V Bend(V p, const Sample& s, float t) const {
        float strength=0;
        V offset{};
        V last=s.player;
        for (int i=1;i<count;++i) {
            V prev=history[i].player;
            // Reject distant segments before projection/division; the exact
            // .14 squared-radius test below remains authoritative.
            if (p.x<std::min(last.x,prev.x)-.375f || p.x>std::max(last.x,prev.x)+.375f ||
                p.z<std::min(last.z,prev.z)-.375f || p.z>std::max(last.z,prev.z)+.375f) {
                last=prev;
                continue;
            }
            V delta=last-prev;
            delta.y=0;
            float length2=Sq(delta);
            float k=Sat(Dot(p-prev,delta)/std::max(.000001f,length2));
            V diff=p-Mix(prev,last,k);
            last=prev;
            if (Sq(diff)>.14f || std::abs(diff.y)>.18f) continue;
            float age=(i-1+t-k*(i==1?t:1.f))*.05f;
            float u=std::max(0.f,age-.12f);
            float decay=std::exp(-2.35f*u)*(std::cos(4.15f*u)+.79f*std::sin(4.15f*u));
            diff.y=0;
            float pressure=Smooth((.34f-std::sqrt(Sq(diff)))*4.f)*decay;
            if (std::abs(pressure)<=std::abs(strength)) continue;
            strength=pressure;
            offset=(Unit(delta)*1.32f+diff*(1.88f/std::sqrt(.00065f+Sq(diff))))*pressure;
            if (strength>.99f) break;
        }
        for (auto foot:s.feet) {
            if (Sq(foot-s.player)>.8f) continue;
            V diff=p-foot;
            float force=Smooth(1-Sq(diff)*17.f);
            diff.y=0;
            offset=offset+Unit(diff)*(.8f*force);
            strength=std::min(1.f,strength+.52f*force);
        }
        offset.y=strength;
        return offset;
    }
};

inline uint32_t Hash(uint32_t x) {
    x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; return x^(x>>16);
}
struct Random {
    uint32_t state;
    float operator()() {
        state^=state<<13; state^=state>>17; state^=state<<5;
        return float(state>>8)*(1.f/16777216.f);
    }
};

// Cache only the deterministic part of a ground sample. Each tile compares
// exactly the ordered plane coefficients used by GroundGrid::At (first 32).
// The world coordinates, season and density then fully determine jitter,
// plane choice, angle and patch. Never reuse visibility or animated vertices.
class PlantCache {
    friend struct Meadow;
    struct Root {
        V point;
        uint32_t state;
        unsigned slot;
        int plane;
        bool prepared, flower;
        float angle, dx, dz, patch, height;
    };
    static constexpr unsigned Batch = 16;
    struct Block {
        unsigned count = 0;
        int owner = -1;
        std::array<Root, Batch> roots;
    };
    struct Tile {
        int x = 0, z = 0, season = -1, density = 0, count = 0;
        bool leaves = false;
        std::array<Plane, 32> planes;
        // 309 autumn samples at maximum density. Larger future counts
        // use the same math with a temporary root.
        std::array<int, 20> slots;
    };
    std::vector<Tile> tiles{ 1024 };
    std::vector<Block> blocks{ 2048 };
    unsigned next = 0;

    // The saved xorshift state follows the angle sample. That exact state
    // determines both the golden-angle sequence and the five draws per blade.
    // Keep only visible clumps and validate the full state on slot reuse.
    struct Blade {
        float dx, dz, scatter, height, bend, width, hue;
    };
    struct Clump {
        uint32_t state = 0;
        int count = 0;
        std::array<Blade, 7> blades;
    };
    std::vector<Clump> clumps{ 4096 };
    unsigned nextClump = 0;

    const auto& Blades(Root& r, int count) {
        const auto& cached = clumps[r.slot];
        if (cached.state == r.state && cached.count >= count) return cached.blades;
        r.slot = nextClump;
        nextClump = (nextClump + 1) % clumps.size();
        auto& c = clumps[r.slot];
        c.state = r.state;
        c.count = count;
        Random rng{ r.state };
        float dx = r.dx, dz = r.dz;
        for (int j = 0; j < count; ++j) {
            c.blades[j] = { dx, dz, rng(), .64f + .64f * rng(), .14f + .44f * rng(), .007f + .006f * rng(), rng() };
            const float old = dx;
            dx = -.737394f * dx - .675463f * dz;
            dz = .675463f * old - .737394f * dz;
        }
        return c.blades;
    }

  public:
    Tile& Begin(const Ground& grid, int head, int x, int z, const Settings& settings, bool leaves) {
        Tile& tile = tiles[(unsigned(x) & 31) + 32 * (unsigned(z) & 31)];
        bool same = tile.x == x && tile.z == z && tile.season == settings.season &&
                    tile.density == settings.density && tile.leaves == leaves;
        int n = 0;
        while (head >= 0 && n < 32) {
            const auto& plane = grid.NextPlane(head);
            if (!same || n >= tile.count || std::memcmp(&tile.planes[n], &plane, sizeof(Plane))) {
                tile.planes[n] = plane;
                same = false;
            }
            ++n;
        }
        if (!same || tile.count != n) {
            tile.leaves = leaves;
            tile.x = x;
            tile.z = z;
            tile.season = settings.season;
            tile.density = settings.density;
            tile.count = n;
            tile.slots.fill(-1);
        }
        return tile;
    }

    // Bounded FIFO. Blocks are assigned only as the visible prefix grows.
    // The reverse link is an index, so a copied Meadow owns its own cache.
    template <bool Leaves>
    Root& Get(Tile& tile, int i, uint32_t seed, Root& scratch) {
        const unsigned page = unsigned(i) / Batch;
        Root* result = &scratch;
        if (page < tile.slots.size()) {
            auto& slot = tile.slots[page];
            if (slot < 0) {
                slot = int(next);
                next = (next + 1) % blocks.size();
                auto& b = blocks[slot];
                if (b.owner >= 0) {
                    auto& prior = tiles[b.owner / 20].slots[b.owner % 20];
                    if (&prior != &slot && prior == slot) prior = -1;
                }
                b.owner = int(&tile - tiles.data()) * 20 + int(page);
                b.count = 0;
            }
            auto& b = blocks[slot];
            const unsigned at = unsigned(i) % Batch;
            result = &b.roots[at];
            if (at < b.count) return *result;
            // Calls visit a tile's samples in strictly increasing order.
            b.count = at + 1;
        }
        auto& r = *result;
        Random rng{ Hash(seed + uint32_t(i)) | 1u };
        constexpr float jitter = Leaves ? .08f : .07f;
        const float ux = (seed & 1023) * (1.f / 1024) + i * .75487767f + jitter * rng();
        const float uz = ((seed >> 10) & 1023) * (1.f / 1024) + i * .56984029f + jitter * rng();
        // Preserve the original rounding for the two placement formulas.
        const float x = Leaves ? tile.x + ux - std::floor(ux) : tile.x + (ux - std::floor(ux));
        const float z = Leaves ? tile.z + uz - std::floor(uz) : tile.z + (uz - std::floor(uz));
        r.plane = -1;
        for (int j = 0; j < tile.count; ++j) {
            const auto& p = tile.planes[j];
            if (!p.Contains(x, z)) continue;
            const float y = p.Y(x, z);
            if (r.plane < 0 || y > r.point.y) {
                r.point = { x, y, z };
                r.plane = j;
            }
        }
        r.slot = 0;
        r.state = rng.state;
        r.prepared = false;
        return r;
    }
};

// Tall saplings are authored placements in enclosed forest scenes. The native
// collision/room meshes put the Lost Woods crossroads on 400-unit squares
// and the Woods of Mystery on 480-unit octagons; turf also covers their
// traffic lanes, so a texture match alone cannot identify a safe planting.
// Coordinates below use the collision headers' original game-unit space.
// Keep each root in its own peripheral pocket, on the reviewed floor height,
// with room for the full sway/crown (smaller plants in the compact corners).
inline constexpr float ForestTreeCrownReach = 1.9f;
inline constexpr float ForestTreeCrownHeight = 3.65f;
struct ForestTreeSite {
    int x, y, z;
    float scale;
};
inline constexpr ForestTreeSite lostWoodsTrees[] = {
    // spot10 normal rooms: the tunnel axes and room centres are left open.
    { -140, 0, -140, .48f },
    { 140, 0, 140, .48f },
    { 660, 0, -140, .48f },
    { 940, 0, 140, .48f },
    { 660, 0, -940, .48f },
    { 940, 0, -660, .48f },
    { 1460, 0, -940, .48f },
    { 1460, 0, -660, .48f },
    { 1460, 0, -1740, .48f },
    { 1740, 0, -1460, .48f },
    { 1460, 0, -2540, .48f },
    { 1740, 0, -2260, .48f },
    { 660, 0, -2540, .48f },
    { 940, 0, -2260, .48f },
    // Larger entry clearing, away from the stump, routes and door mouths.
    { -1280, 0, -270, .8f },
    { -730, 0, -270, .8f },
    { -730, 0, 290, .78f },
};
inline constexpr ForestTreeSite sacredMeadowTrees[] = {
    // spot05: preserve the approach, maze, temple entrance and Minuet warp/
    // medallion platform. Plant only on the shoulders of the upper clearing
    // (well south of the altar) and one lower entry clearing pocket.
    { -275, 480, -2700, .78f }, { 275, 480, -2700, .78f }, { -275, 480, -2360, .78f },
    { 275, 480, -2360, .78f },  { -275, 0, 1900, .78f },
};
inline constexpr ForestTreeSite mysteryWoodsTrees[] = {
    // Z2_26SARUNOMORI: choose two unobstructed diagonals per octagonal
    // room, on the native floor, away from the 160-unit cross corridors.
    { -140, 0, 740, .35f },
    { 140, 0, 740, .35f },
    { -140, 0, 140, .35f },
    { 140, 0, -140, .35f },
    { -140, 0, -1020, .35f },
    { 140, 0, -740, .35f },
    { -1020, 0, 740, .35f },
    { -740, 0, 1020, .35f },
    { -1020, 0, -140, .35f },
    { -740, 0, -140, .35f },
    { -1020, 0, -1020, .35f },
    { -740, 0, -740, .35f },
    { -1900, 0, 1020, .35f },
    { -1620, 0, 740, .35f },
    { -1900, 0, -140, .35f },
    { -1620, 0, 140, .35f },
    // Native tree/prop collisions occupy the other corners of this room.
    { -1620, 0, -740, .35f },
};
inline bool ProceduralForestTrees(unsigned scene) {
    // Preserve the existing open forest landscape treatment; these two
    // outdoor scenes do not have the enclosed crossroads/altar problem.
    return scene == 0x55u || scene == (0x10000u | 0x40u);
}
inline const ForestTreeSite* ForestTreeAt(unsigned scene, int ix, int iz) {
    auto find = [&](const auto& sites) -> const ForestTreeSite* {
        for (const auto& site : sites) {
            // A root on a tile boundary belongs to exactly one tile.
            if (site.x >= ix * 60 && site.x < (ix + 1) * 60 && site.z >= iz * 60 && site.z < (iz + 1) * 60)
                return &site;
        }
        return nullptr;
    };
    switch (scene) {
        case 0x5bu:
            return find(lostWoodsTrees);
        case 0x56u:
            return find(sacredMeadowTrees);
        case 0x10000u | 0x64u:
            return find(mysteryWoodsTrees);
        default:
            return nullptr;
    }
}

struct Meadow {
    mutable PlantCache plants;
    bool active=false;
    bool waitingForRoad=false, roadOnly=false;
    int slot=0;
    unsigned scene=0, pendingScene=0;
    bool hasPendingScene=false;
    bool IsMM() const { return (scene & 0x10000u)!=0; }
    Ground ground;
    DistantGround distantGround;
    CoverGrid kokiriRoad;
    CoverKey coverContext{};
    bool fullScene = false, hasCoverContext = false;
    bool hasKokiriRoad=false;
    Trail trail;
    Sample input;
    Settings settings;
    // 60 world units per local unit. Reserve roughly 50 game units around each
    // open mouth, plus each seasonal element's horizontal reach. Height
    // qualification preserves turf on separate floors above/below a grotto.
    static constexpr float GrottoRadius = .85f;
    static constexpr float GrottoHeight = .85f;
    std::array<V,32> grottoMouths{};
    unsigned grottoCount=0;

    // Cheap per-tile broad phase: don't walk the mouth list or compute
    // additional stem extents for every blade elsewhere in a big meadow.
    bool GrottoNearTile(int x,int z,float tileSize) const {
        const float half=tileSize*.5f;
        const float pad=half+GrottoRadius+1.0f;
        for (unsigned i=0;i<grottoCount;++i) {
            if (std::abs(grottoMouths[i].x-(x+half))<=pad &&
                std::abs(grottoMouths[i].z-(z+half))<=pad) return true;
        }
        return false;
    }

    bool GrottoExcluded(V p,float reach=0.f) const {
        const float radius=GrottoRadius+reach;
        for (unsigned i=0;i<grottoCount;++i) {
            const V d=p-grottoMouths[i];
            if (std::abs(d.y)<=GrottoHeight && Square(d.x)+Square(d.z)<=Square(radius)) return true;
        }
        return false;
    }

    int DistantRange() const { return std::min(46, settings.distance * 2 + 4); }
    void BeginGround(V eye) {
        grottoCount=0;
        hasKokiriRoad=false;
        ground.Begin(eye,settings.distance);
        if (settings.distant) distantGround.Begin(eye,DistantRange());
    }
    void AddGround(V a,V b,V c) {
        ground.Add(a,b,c);
        if (settings.distant) distantGround.Add(a,b,c);
    }
    void AddKokiriRoad(V a,V b,V c) {
        if (!hasKokiriRoad) {
            // Legacy and incomplete packets stream normally without sharing a grid.
            kokiriRoad.Begin(input.eye, settings.distant ? DistantRange() : settings.distance, input.player.y,
                             hasCoverContext, coverContext);
            hasKokiriRoad=true;
        }
        kokiriRoad.Add(a,b,c);
    }
    bool KokiriRoadExcluded(V p) const {
        return hasKokiriRoad && kokiriRoad.NearHeight(p,.22f);
    }
    void ResetScope(bool retainGrottos=false) {
        active=false; waitingForRoad=false; roadOnly=false; slot=0; hasPendingScene=false;
        fullScene = hasCoverContext = false;
        if (!retainGrottos) grottoCount=0;
    }
    // Road decals use depth compare without depth write, and may alpha blend.
    // Turf must never be collected during the translucent road scope.
    bool RoadReceiver(bool road, bool depthCompare, bool modelOpacity, bool framebuffer, bool primitiveDepth) const {
        return active && !IsMM() && road && depthCompare && !modelOpacity && !framebuffer && !primitiveDepth;
    }
    // Each field is a single self-contained command. Malformed or interrupted
    // sequences cannot read past a display list or into the next scene.
    bool Command(uint32_t w0, uint32_t w1) {
        int code=(w0>>16)&255;
        uint32_t lo=w0&65535;
        if (code==FIELD_GRASS_WAIT_ROAD) {
            if (active && !IsMM() && !roadOnly && slot==6 && lo==0 && w1==0) {
                active=false;
                waitingForRoad=true;
            } else ResetScope();
            return false;
        }
        if (code==FIELD_GRASS_ROAD_BEGIN) {
            if (waitingForRoad && !active && !IsMM() && slot==6 && lo==0 && w1==0) {
                waitingForRoad=false;
                active=true;
                roadOnly=true;
            } else ResetScope();
            return false;
        }
        if (code==FIELD_GRASS_ROAD_END) {
            const bool draw=active && roadOnly && slot==6 && lo==0 && w1==0;
            ResetScope(draw);
            return draw;
        }
        if (code==20) {
            ResetScope();
            if (lo<=1 && w1<=65535) {
                hasPendingScene=true;
                pendingScene=(lo<<16)|w1;
            }
            return false;
        }
        if (code == FIELD_GRASS_CONTEXT) {
            if (active && slot == 6 && fullScene && !roadOnly && !hasKokiriRoad && !hasCoverContext) {
                coverContext = { scene, lo, w1, settings.season };
                hasCoverContext = true;
            } else {
                hasCoverContext = false;
            }
            return false;
        }
        // 21: optional complete signed XYZ mouth packet, repeated only
        // inside an initialized grass scope. Never advance the 0-6 sequence.
        if (code==21) {
            if (active && slot==6 && grottoCount<grottoMouths.size()) {
                grottoMouths[grottoCount++]=V{float(int16_t(lo)),float(int16_t(w1>>16)),float(int16_t(w1))}*(1.f/60);
            }
            return false;
        }
        if (!code) {
            const unsigned identity=hasPendingScene ? pendingScene : (lo>>10);
            const bool complete = hasPendingScene;
            ResetScope();
            fullScene = complete;
            if (scene != identity) trail.count = 0;
            scene = identity;
            input.tick=w1;
            settings.density=std::clamp(int(lo&3),1,3);
            settings.distance=std::clamp(int((lo>>2)&31),6,20);
            settings.season=(lo>>7)&3;
            settings.paused=(lo&512)!=0;
        } else if (code!=slot || waitingForRoad || roadOnly) {
            ResetScope();
            return false;
        } else if (code<=4) {
            V point=V{float(int16_t(lo)),float(int16_t(w1>>16)),float(int16_t(w1))}*(1.f/60);
            if (code==1) input.eye=point;
            else if (code==2) input.player=point;
            else input.feet[code-3]=point;
        } else if (code==5) {
            settings.livingForest = (lo & FIELD_GRASS_LIVING_FOREST) != 0;
            settings.light = std::clamp(float(lo & ~FIELD_GRASS_LIVING_FOREST) / 205.f, .34f, 1.06f);
            settings.distant=w1<=2 ? int(w1) : 0;
            trail.Push(input);
            BeginGround(input.eye);
            active=true;
        } else {
            bool draw=active;
            ResetScope(draw);
            return draw;
        }
        slot=code+1;
        return false;
    }
    int NearBudget() const {
        if (settings.density==1) return 12000;
        // Nearest terrain rings are visited before the cap can truncate the
        // outer silhouettes. Bound exceptional wide field submissions
        // without touching the player's density setting or autumn litter.
        if (settings.season==1) return settings.density==2 ? 30000 : 60000;
        if (settings.season==3) return settings.density==2 ? 22000 : 36000;
        return settings.density==2 ? 27000 : 48000;
    }

    // Spend the geometry budget on the foreground. Keep the original cupped
    // five-petal flower near the camera or player, use a pointed quad per
    // petal in the middle ground, and one colored petal silhouette at distance.
    // The same world-space flower centers, colors and height are retained.
    enum class BloomLOD { Detailed, Medium, Distant };
    static BloomLOD FlowerLOD(float distance, float playerRange) {
        if (distance < 2.65f || playerRange < .81f) return BloomLOD::Detailed;
        return distance < 4.25f ? BloomLOD::Medium : BloomLOD::Distant;
    }
    static int FlowerTriangles(BloomLOD lod) {
        return lod == BloomLOD::Detailed ? 40 : lod == BloomLOD::Medium ? 14 : 8;
    }

    // Keep a spatially stable subset of ordinary silhouettes at middle/far
    // range instead of re-randomizing all blades or globally lowering density.
    // Bloom stems, player trails and close blades are never removed.
    static float BladeCoverage(int blades, int blade, float fill, uint32_t seed) {
        const int keep = blades >= 4 ? 3 : 2;
        if (blade < keep || fill <= 0.f) return 1.f;
        const float rank = (Hash(seed + uint32_t(blade)*971u)&255u)*(1.f/256.f);
        return 1.f-Smooth((fill-(.15f+.46f*rank))/.23f);
    }
    int DistantBudget() const {
        return settings.distant ? (settings.distant==2 ? 7200 : 2400)*settings.density : 0;
    }
    int Budget() const { return NearBudget()+DistantBudget(); }

    // R3 reconstruction: low, broad grass silhouettes over the tapering outer
    // band and beyond it. Separate sampling keeps the whole R2 pass unchanged.
    // Coarse two-unit terrain tiles and one triangle per blade bound the cost.
    template<class Emit> int DrawDistant(const Camera& camera,const Sample& s,float t,Emit& emit) const {
        const int cap=DistantBudget();
        if (!cap) return 0;
        const float inner=settings.distance*.54f, outer=float(DistantRange());
        const bool winter=settings.season==2;
        const V low=winter ? V{.46f,.59f,.60f} : settings.season==1 ? V{.46f,.32f,.12f} : V{.16f,.47f,.24f};
        const V high=winter ? V{.96f,.97f,1.f} : settings.season==1 ? V{.98f,.73f,.26f} : V{.77f,.85f,.22f};
        const V root=(winter ? V{.24f,.35f,.39f} : settings.season==1 ? V{.21f,.13f,.05f} :
                     V{.074f,.218f,.102f})*settings.light;
        const int samples=(settings.distant==2?18:6)*settings.density;
        const float spread=std::max(1.f,camera.tanX/.71f);
        const float load=std::max(1.f,outer/28.f)*std::sqrt(spread);
        int count=0;
        distantGround.Visit([&](int ix,int iz,int head) {
            const V cell{ix+1.f-s.eye.x,0,iz+1.f-s.eye.z};
            const float range=std::sqrt(Sq(cell));
            if (range+2.f<inner || range-2.f>outer || !distantGround.Visible(head,cell,s.eye,camera)) return true;
            const bool nearGrotto=GrottoNearTile(ix,iz,2.f);
            const uint32_t seed=Hash(uint32_t(ix)*0x8da6b343u ^ uint32_t(iz)*0xd8163841u ^ 0x174a2b19u);
            // Spatially stable low-discrepancy prefixes. Keep a small amount of
            // overlap at the join and fade the last band to the authored turf.
            const float amount=samples/load;
            for (int i=0;i<amount;++i) {
                Random rng{Hash(seed+uint32_t(i))|1u};
                const float ux=(seed&1023)*(1.f/1024)+i*.75487767f+.09f*rng();
                const float uz=((seed>>10)&1023)*(1.f/1024)+i*.56984029f+.09f*rng();
                const float x=ix+2*(ux-std::floor(ux)), z=iz+2*(uz-std::floor(uz));
                const auto* plane=distantGround.At(head,x,z);
                if (!plane) continue;
                const V base{x,plane->Y(x,z)-.008f,z}, e=base-s.eye;
                const float d=Dot(e,camera.forward);
                if (d<0.f || std::abs(Dot(e,camera.right))>d*camera.tanX+.5f ||
                    std::abs(Dot(e,camera.up))>d*camera.tanY+.6f) continue;
                const float dist=std::sqrt(Sq(e));
                const float playerRange=Square(x-s.player.x)+Square(z-s.player.z);
                if (playerRange<16.f) continue;
                if (KokiriRoadExcluded(base)) continue;
                const float fade=Smooth((dist-inner)/(settings.distance*.31f))*
                                 Smooth((outer-dist)/(outer*.18f))*Smooth((playerRange-16.f)/9.f)*
                                 Smooth(amount-i);
                if (fade<=0.f) continue;
                // Wind varies in world space at the same cadence as the near grass.
                const float patch=.6f*std::sin(x*1.44f+std::sin(-z*1.61f))+.4f*std::cos(-z*2.42f-x*.67f);
                const float gust=Square(.5f+.5f*std::sin(x*1.45f-z*.52f-4.6f*t+.55f*std::sin(-z*2.1f+x*.64f-t*1.3f)));
                const float h=(.11f+.045f*patch+.075f*rng())*(winter?.73f:1.f)*fade;
                const float w=(.075f+.06f*rng())*(settings.distant==2?.82f:1.f)*fade;
                V edge=camera.right*w;
                // Keep the full footprint on the eligible triangle and on its slope.
                for (int attempt=0;attempt<3 && (!plane->Contains(base.x-edge.x,base.z-edge.z) ||
                          !plane->Contains(base.x+edge.x,base.z+edge.z));++attempt) edge=edge*.5f;
                if (!plane->Contains(base.x-edge.x,base.z-edge.z) || !plane->Contains(base.x+edge.x,base.z+edge.z))
                    continue;
                edge.y=plane->slopeX*edge.x+plane->slopeZ*edge.z;
                if (KokiriRoadExcluded(base-edge) || KokiriRoadExcluded(base+edge)) continue;
                const V tip=base+V{h*(.22f+.46f*gust),h,-h*.16f*gust};
                if (nearGrotto && GrottoExcluded(base,.26f)) continue;
                const float hue=Sat(.38f+.28f*patch+.37f*rng());
                const V color=Mix(low,high,hue)*settings.light;
                const V foot=Mix(root,color,.29f);
                emit(Vertex{base-edge,foot},Vertex{base+edge,foot},Vertex{tip,color*(.92f+.12f*gust)});
                if (++count>=cap) return false;
            }
            return true;
        });
        return count;
    }

    // The understory reuses the captured terrain, trail and dynamic vertex buffer.
    // Charge whole plants to the existing near budget, prioritizing nearby rings.
    template <class Emit> int DrawForest(const Camera& camera, const Sample& s, float t, float f, Emit& emit) const {
        if (!settings.livingForest)
            return 0;
        const float radius = std::min(11.f, float(settings.distance));
        const int budget = NearBudget() / 10;
        const bool autumn = settings.season == 1;
        const bool winter = settings.season == 2;
        const V leafBase = autumn ? V{ .88f, .37f, .074f } : V{ .22f, .53f, .106f };
        const V bark = V{ .26f, .177f, .084f } * settings.light;
        const V up{ 0, 1, 0 };
        const V wind{ .941f, 0, -.338f };
        int count = 0;
        auto tri = [&](V a, V b, V c, V ca, V cb, V cc) {
            emit(Vertex{ a, ca }, Vertex{ b, cb }, Vertex{ c, cc });
            ++count;
        };
        auto stem = [&](V a, V b, V edge, V col) {
            V tip = edge * .56f;
            tri(a - edge, a + edge, b + tip, col * .67f, col, col * 1.15f);
            tri(a - edge, b + tip, b - tip, col * .67f, col * 1.15f, col * .79f);
        };
        auto leaf = [&](V p, V axis, V side, V col) {
            const V mid = p + axis * .47f + up * (.19f * std::sqrt(Sq(axis)));
            tri(p, mid - side, mid + side, col * .48f, col * .82f, col);
            tri(mid - side, p + axis, mid + side, col * .82f, col * 1.26f, col);
        };
        ground.Visit([&](int ix, int iz, int head) {
            // Keep the original stable fern distribution. Only the nursery of
            // tall plants changes in the reviewed enclosed forest scenes.
            uint32_t seed = Hash(uint32_t(ix) * 0x8da6b343u ^ uint32_t(iz) * 0xd8163841u ^ 0xaef2b3c0u);
            const auto* site = ForestTreeAt(scene, ix, iz);
            const bool randomTree = (seed & 31u) < 2u;
            const bool tree = site || (ProceduralForestTrees(scene) && randomTree);
            if (!tree && (winter || randomTree || (seed & 31u) >= unsigned(5 + 2 * settings.density)))
                return true;
            Random rng{ seed | 1u };
            const float randomX = ix + .14f + .72f * rng(), randomZ = iz + .14f + .72f * rng();
            const float x = site ? site->x / 60.f : randomX;
            const float z = site ? site->z / 60.f : randomZ;
            const float range2 = Square(x - s.eye.x) + Square(z - s.eye.z);
            if (range2 >= Square(radius))
                return true;
            const auto* plane = ground.At(head, x, z);
            if (!plane || Square(plane->slopeX) + Square(plane->slopeZ) > .31f)
                return true;
            const V root{ x, plane->Y(x, z), z };
            // A reloaded room, replacement mesh or overlapping ledge may put
            // another turf surface here; do not move an authored sapling up
            // onto it. This also rules out a raised platform under its root.
            if (site && std::abs(root.y - site->y / 60.f) > .2f)
                return true;
            const V centre = root + up * (tree ? 1.33f : .36f) - s.eye;
            const float margin = tree ? 1.85f : .79f;
            const float d = Dot(centre, camera.forward);
            if (d < -margin || std::abs(Dot(centre, camera.right)) > d * camera.tanX + margin ||
                std::abs(Dot(centre, camera.up)) > d * camera.tanY + margin)
                return true;
            const float treeScale = site ? site->scale : 1.f;
            const auto covered = [&](V point) {
                if (!tree)
                    return KokiriRoadExcluded(point);
                // Raised paths, bridges or platforms can cover turf at a
                // different elevation. Consider the full sapling envelope,
                // not just paving at its root's exact floor height.
                const float halfHeight = ForestTreeCrownHeight * treeScale * .5f;
                return hasKokiriRoad && kokiriRoad.NearHeight(point + up * halfHeight, halfHeight + .22f);
            };
            if (covered(root) || GrottoExcluded(root, tree ? 2.12f : 1.32f))
                return true;
            // Reject the verge of paving, open banks and discontinuous slopes.
            // Ferns need root support; trees need their full animated crown
            // circle on uninterrupted turf (including the open forest scenes).
            // Adjacent turf triangles at the same level may support the root.
            const float reach = tree ? ForestTreeCrownReach * treeScale : .34f;
            for (V offset : { V{ reach, 0, 0 }, V{ -reach, 0, 0 }, V{ 0, 0, reach }, V{ 0, 0, -reach },
                              V{ .7071f * reach, 0, .7071f * reach }, V{ -.7071f * reach, 0, .7071f * reach },
                              V{ .7071f * reach, 0, -.7071f * reach }, V{ -.7071f * reach, 0, -.7071f * reach } }) {
                if (!tree && offset.x != 0 && offset.z != 0)
                    continue;
                offset.y = plane->slopeX * offset.x + plane->slopeZ * offset.z;
                if (covered(root + offset) || !ground.NearHeight(root + offset, .096f))
                    return true;
            }
            const float range = std::sqrt(range2);
            const float fade = Smooth((radius - range) * .44f);
            const float size = (.74f + .26f * rng()) * fade * treeScale;
            const float detail = Smooth((5.5f - range) * .85f);
            const float phase = .68f * x + 1.6f * z;
            const float time = t - .21f * Dot(root, wind);
            const float gust = Square(.5f + .5f * std::sin(2.11f * time + .38f * std::sin(phase + time)));
            const float bend =
                .09f + .12f * std::sin(2.78f * time + phase) + gust * (.82f + .19f * std::sin(5.7f * time));
            const V contact = trail.Bend(root, s, f);
            const float angle = rng() * 6.2831853f;
            V dir{ std::cos(angle), 0, std::sin(angle) };
            const V shade = leafBase * ((.69f + .34f * rng()) * settings.light);
            if (tree) {
                // Two crossed, tapered trunk strips and six spreading shoots. Keep
                // the root fixed even when a passing player brushes the crown.
                const int pairs = winter ? 0 : (range < 5.5f ? 4 : 2);
                if (count + 8 + 6 * (4 + 4 * pairs) > budget)
                    return true;
                const V lean = wind * (.245f * bend) + V{ contact.x, 0, contact.z } * .035f;
                const V knee = root + (up * 1.23f + dir * .105f + lean * .24f) * size;
                const V crown = root + (up * 2.76f - dir * .092f + lean) * size;
                for (V edge : { V{ .093f, 0, 0 }, V{ 0, 0, .093f } }) {
                    stem(root - up * .019f, knee, edge * size, bark);
                    stem(knee, crown, edge * (size * .56f), bark);
                }
                for (int b = 0; b < 6; ++b) {
                    const V across{ -dir.z, 0, dir.x };
                    // Keep lower-detail branch endpoints and colors invariant
                    // when the inner leaf pairs finish fading out.
                    Random branch{ Hash(seed + unsigned(b) * 971u) | 1u };
                    const float flutter = std::sin(8.1f * time + phase + 2.7f * b);
                    const V start = Mix(knee, crown, b * .2f);
                    const V end = start + (dir * (.85f - .067f * b) + up * (.48f + .144f * branch()) +
                                           wind * (.11f * bend + .047f * flutter)) *
                                              size;
                    stem(start, end, across * (.022f * size), bark);
                    stem(start, end, up * (.021f * size), bark);
                    for (int j = 0; j < pairs; ++j) {
                        const V base = Mix(start, end, 1.f - .19f * j);
                        for (float sign : { -1.f, 1.f }) {
                            V axis = across * (sign * .29f) + dir * .17f + up * (.21f * rng() - .14f + .062f * flutter);
                            const float extent = size * (j < 2 ? 1.f : detail);
                            leaf(base, axis * extent, (dir + up * .36f) * (.082f * extent),
                                 shade * (.89f + .24f * branch()));
                        }
                    }
                    dir = dir * (-.73737f) + across * .67549f;
                }
            } else {
                const int fronds = range < 5.5f ? 6 : 4;
                if (count + fronds * 24 > budget)
                    return true;
                const V flex = wind * (.19f * bend) + V{ contact.x * .14f, -.32f * contact.y, contact.z * .14f };
                for (int b = 0; b < fronds; ++b) {
                    const V across{ -dir.z, 0, dir.x };
                    V prev = root;
                    const float span = size * (b < 4 ? 1.f : detail);
                    const float h = .46f + .34f * rng();
                    for (int j = 1; j <= 4; ++j) {
                        const float u = j * .25f;
                        const V tip =
                            root + (dir * (.52f * u * u) + up * (h * u * (2.57f - 1.78f * u)) + flex * u) * span;
                        stem(prev, tip, across * (.012f * span), shade * .8f);
                        for (float sign : { -1.f, 1.f }) {
                            const V axis = across * (sign * (.245f - .17f * u)) + dir * .11f + up * (.094f - .12f * u);
                            leaf(tip, axis * span, dir * (.046f * span), shade * (.64f + .43f * u));
                        }
                        prev = tip;
                    }
                    dir = dir * (-.73737f) + across * .67549f;
                }
            }
            return count + 32 <= budget;
        });
        return count;
    }

    // Autumn litter is actual ground cover, rather than recolored grass.
    // Samples stay anchored to the verified turf triangle: no foliage on
    // roads, walls, shore, or swimming surfaces.
    template <class Emit>
    int DrawAutumnLeaves(const Camera& camera, const Sample& s, float t, float interpolation, Emit& emit,
                         int cap) const {
        const float radius = float(settings.distance);
        int count = 0;
        ground.Visit([&](int ix, int iz, int head) {
            const V cell{ix+.5f-s.eye.x, 0, iz+.5f-s.eye.z};
            const float range = std::sqrt(Sq(cell));
            if (range > radius+1 || !ground.Visible(head,cell,s.eye,camera)) return true;
            const bool nearGrotto=GrottoNearTile(ix,iz,1.f);
            const float lod = Smooth((range-2.f)/std::max(3.f,radius*.54f));
            const uint32_t seed = Hash(uint32_t(ix)*0xa341316cu ^ uint32_t(iz)*0xc8013ea4u ^ 0x4f6f7be3u);
            const uint32_t paving = hasKokiriRoad ? kokiriRoad.CoverBands(ix, iz) : 0;
            // Broad drifts separated by exposed ground, not a uniform carpet.
            const float drift = .5f+.25f*std::sin(ix*.83f+std::cos(iz*.7f))+
                                .25f*std::sin(iz*1.18f-ix*.51f);
            // Concentrate leaf litter into thick drifts while preserving
            // irregular exposed areas. Fewer samples in the distant band.
            const float cluster=Smooth((drift-.18f)*1.82f);
            const float wide=std::sqrt(std::max(1.f,camera.tanX/.71f));
            const float samples=settings.density*(7.f+96.f*cluster)*(1.f-.86f*lod)/wide;
            auto& tile = plants.Begin(ground, head, ix, iz, settings, true);
            for (int i=0; i<samples; ++i) {
                PlantCache::Root scratch;
                auto& root = plants.Get<true>(tile, i, seed, scratch);
                if (root.plane < 0) continue;
                const auto* plane = &tile.planes[root.plane];
                const V p = root.point, e = p - s.eye;
                const float x = p.x, z = p.z;
                const float d=Dot(e,camera.forward);
                if (d<-.15f || std::abs(Dot(e,camera.right))>d*camera.tanX+.3f ||
                    std::abs(Dot(e,camera.up))>d*camera.tanY+.3f) continue;
                const float dist=std::sqrt(Sq(e));
                const float fade=Smooth((radius-dist)*4.f/radius)*Smooth(samples-i);
                if (fade<=0.f) continue;
                // The leaf rim shares the root height and fits the tile apron.
                const bool checkCover = kokiriRoad.CanCover(paving, p.y);
                if (checkCover && KokiriRoadExcluded(p)) continue;
                if (!root.prepared) {
                    Random source{ root.state };
                    root.angle = 6.283185f * source();
                    root.dx = std::cos(root.angle);
                    root.dz = std::sin(root.angle);
                    root.state = source.state;
                    root.prepared = true;
                }
                Random rng{ root.state };
                const V dir{ root.dx, 0, root.dz }, side{ -dir.z, 0, dir.x };
                const float gust=Square(.5f+.5f*std::sin(x*2.3f-z*.65f-t*3.4f));
                // Sample the swept footpath only close enough to have contact.
                const V force = Square(x-s.player.x)+Square(z-s.player.z)<4.f
                                    ? trail.Bend(p,s,interpolation) : V{};
                const float press=Sat(force.y);
                // Folded, pointed leaf silhouette with a raised central
                // vein; tip curls in wind and a footstep kicks it slightly.
                const bool detailed = dist < 6.f;
                const int cost = detailed ? 8 : 2;
                if (count+cost>cap) return false;
                const float size=(.035f+.063f*rng())*(1.f+lod*.4f)*fade;
                const float width=size*(.43f+.22f*rng());
                V offset=V{force.x,0,force.z}*(.025f*press);
                const V base=p+offset;
                if (nearGrotto && GrottoExcluded(p,.025f+size+width)) continue;
                const std::array<V,6> rim={base-dir*size,base-dir*(size*.32f)+side*width,
                    base+dir*(size*.34f)+side*(width*.76f),base+dir*size,
                    base+dir*(size*.34f)-side*(width*.76f),base-dir*(size*.32f)-side*width};
                bool fits=true;
                for (auto v : rim) {
                    if (!plane->Contains(v.x, v.z) || (checkCover && KokiriRoadExcluded(v))) {
                        fits = false;
                        break;
                    }
                }
                if (!fits) continue;
                const float layer=(Hash(seed+uint32_t(i)*41u)&255u)*(1.f/255.f)*.022f*cluster;
                auto terrain=[&](V v,float lift) {
                    v.y=plane->Y(v.x,v.z)+.009f+layer+lift;
                    return v;
                };
                const V shades[]={{.74f,.29f,.065f},{.99f,.62f,.12f},{.58f,.15f,.055f},
                                  {.84f,.44f,.10f},{.46f,.25f,.10f}};
                V c=shades[std::min(4,int(rng()*5.f))]*settings.light*(.76f+.24f*rng());
                const float curl=size*(.07f+.13f*gust+.22f*press);
                // Stable small height variation lets overlapping leaves read
                // as layered litter rather than coplanar flashing decals.
                const V mid=terrain(base,curl*.42f);
                if (!detailed) {
                    emit(Vertex{terrain(rim[0],0),c*.8f},Vertex{terrain(rim[2],curl),c},
                         Vertex{terrain(rim[4],curl*.3f),c*.89f});
                    emit(Vertex{terrain(rim[2],curl),c},Vertex{terrain(rim[3],curl),c*1.05f},
                         Vertex{terrain(rim[4],curl*.3f),c*.89f});
                } else {
                    const Vertex center{ mid, c * 1.12f };
                    const Vertex first{ terrain(rim[0], 0), c * .85f };
                    Vertex prev = first;
                    for (int k = 1; k < 6; ++k) {
                        const Vertex next{ terrain(rim[k], k == 3 ? curl : 0), c * (k < 3 ? .85f : 1.f) };
                        emit(center, prev, next);
                        prev = next;
                    }
                    emit(center, prev, first);
                    // Narrow tapered midrib follows the raised fold.
                    const V stem=terrain(rim[0],.001f), tip=terrain(rim[3],curl+.002f);
                    const V vein=c*1.24f;
                    emit(Vertex{stem,vein},Vertex{mid-side*(width*.07f)+V{0,.002f,0},vein},
                         Vertex{mid+side*(width*.07f)+V{0,.002f,0},vein});
                    emit(Vertex{mid-side*(width*.07f)+V{0,.002f,0},vein},
                         Vertex{mid+side*(width*.07f)+V{0,.002f,0},vein},Vertex{tip,vein});
                }
                count+=cost;
            }
            return true;
        });
        return count;
    }

    template<class Emit> int Draw(const Camera& camera, float interpolation, Emit emit) const {
        if (!trail.count) return 0;
        float f=settings.paused ? 1.f : Sat(interpolation);
        const Sample s=trail.Current(f);
        const float t=(float(s.tick)+f)*.05f;
        const float radius=float(settings.distance);
        const int tier=settings.density;
        const int understory = DrawForest(camera, s, t, f, emit);
        const int cap = NearBudget() - understory;
        if (settings.season == 1)
            return understory + DrawAutumnLeaves(camera, s, t, f, emit, cap);
        const bool spring=settings.season==3;
        const int clumps=spring ? (tier==1 ? 30 : tier==2 ? 58 : 85) : (tier==1 ? 44 : tier==2 ? 90 : 128);
        const int blades=spring ? (tier==1 ? 2 : 3) : (tier==1 ? 4 : tier==2 ? 6 : 7);
        // Wider views and longer ranges spread distant samples out. Keep
        // the full density around the player before hitting the hard cap.
        float spread=std::max(1.f,camera.tanX/.71f);
        float load=std::max(1.f,radius/14.f)*std::sqrt(spread);
        float falloff=std::min(radius*.79f,10.f)/load;
        float curveLimit=(tier==1?2.7f:tier==2?3.7f:4.7f)/std::sqrt(load);
        const bool winter=settings.season==2;
        const V low=winter ? V{.46f,.59f,.60f} : settings.season==1 ? V{.46f,.32f,.12f} : V{.16f,.47f,.24f};
        const V high=winter ? V{.96f,.97f,1.f} : settings.season==1 ? V{.98f,.73f,.26f} : V{.77f,.85f,.22f};
        const V root=(winter ? V{.24f,.35f,.39f} : settings.season==1 ? V{.21f,.13f,.05f} :
                            V{.074f,.218f,.102f})*settings.light;
        const V up{0,1,0};
        int triangles=0;
        const V ahead=Unit(V{camera.forward.x,0,camera.forward.z});
        ground.Visit([&](int ix,int iz,int head) {
            V cell{ix+.5f-s.eye.x,0,iz+.5f-s.eye.z};
            float range=std::sqrt(Sq(cell));
            if (range>radius+1 || !ground.Visible(head,cell,s.eye,camera)) return true;
            const bool nearGrotto=GrottoNearTile(ix,iz,1.f);
            // Keep a continuous density gradient. At distance fewer, wider
            // silhouettes take over from the curved near blades.
            float lod=Smooth((range-1.5f)/falloff);
            float amount=clumps*(.062f/(load*load)+.938f*Square(1-lod));
            const V offset{ix+.5f-s.player.x,0,iz+.5f-s.player.z};
            const float forward=Dot(offset,ahead);
            const float lateral2=std::max(0.f,Sq(offset)-forward*forward);
            // Reserve a continuous corridor of grass along visible ground
            // ahead of the player, without increasing density at the feet.
            const float lead=Smooth((forward-2.f)*.42f)*
                (1.f-Smooth((std::sqrt(lateral2)-2.2f)/5.f))*
                (1.f-Smooth((range-radius*.76f)/(radius*.24f)));
            amount=std::max(amount,clumps*(spring ? .16f : .11f)*lead/load);
            const uint32_t paving = hasKokiriRoad ? kokiriRoad.CoverBands(ix, iz) : 0;
            if (paving && range>2.f) {
                // Give the verge a modest floor of samples wherever this
                // tile straddles actual paving. Root checks below still
                // reject every sample whose footprint intersects the stone.
                const float cx=ix+.5f, cz=iz+.5f;
                if (const auto* p=ground.At(head,cx,cz)) {
                    const V center{cx,p->Y(cx,cz),cz};
                    bool covered=KokiriRoadExcluded(center), verge=false;
                    for (V o : {V{.72f,0,0},V{-.72f,0,0},V{0,0,.72f},V{0,0,-.72f}}) {
                        o.y=p->slopeX*o.x+p->slopeZ*o.z;
                        if (KokiriRoadExcluded(center+o)!=covered) {
                            verge = true;
                            break;
                        }
                    }
                    if (verge) amount=std::max(amount,clumps*.23f*(1.f-Smooth((range-radius*.72f)/(radius*.28f)))/load);
                }
            }
            uint32_t seed=Hash(uint32_t(ix)*0xa341316cu ^ uint32_t(iz)*0xc8013ea4u ^ 331u);
            bool nearTrail=false;
            for (int j=0;j<trail.count;++j) {
                V q=trail.history[j].player;
                if (Square(q.x-ix-.5f)+Square(q.z-iz-.5f)<1.55f) { nearTrail=true; break; }
            }
            const float playerTile=Square(s.player.x-ix-.5f)+Square(s.player.z-iz-.5f);
            const float densityLOD=nearTrail ? 1.f : 1.f-.30f*Smooth((range-5.8f)/4.2f)*Smooth((playerTile-9.f)/9.f);
            amount*=densityLOD;
            auto& tile = plants.Begin(ground, head, ix, iz, settings, false);
            for (int i=0;i<amount;++i) {
                PlantCache::Root scratch;
                auto& sample = plants.Get<false>(tile, i, seed, scratch);
                if (sample.plane < 0) continue;
                const auto* plane = &tile.planes[sample.plane];
                const V p = sample.point, e = p - s.eye;
                const float x = p.x, z = p.z;
                float d=Dot(e,camera.forward);
                if (d<-.35f || std::abs(Dot(e,camera.right))>d*camera.tanX+.52f ||
                    std::abs(Dot(e,camera.up))>d*camera.tanY+.6f) continue;
                float distance=std::sqrt(Sq(e));
                float fade=Smooth((radius-distance)*4/radius)*Smooth(amount-i);
                if (fade<=0) continue;
                const bool checkCover = kokiriRoad.CanCover(paving, p.y);
                if (checkCover && KokiriRoadExcluded(p)) continue;
                V force=nearTrail ? trail.Bend(p,s,f) : V{};
                float press=force.y;
                float px=x-s.player.x,pz=z-s.player.z;
                float k=Sat((px*.78f-pz*.33f)/.71f);
                float shadow=.38f*Smooth(1-13.5f*(Square(px-.78f*k)+Square(pz+.33f*k)))+
                             .22f*Smooth(1-8*(px*px+pz*pz));
                // The preview's traveling fronts, smaller ripples, and clump
                // variation share world coordinates across tiles and cameras.
                float y=-z;
                if (!sample.prepared) {
                    Random rng{ sample.state };
                    sample.patch=.44f*std::sin(x*1.44f+std::sin(y*1.61f))+.32f*std::cos(y*2.42f-x*.67f)+
                                .24f*std::sin(x*3.2f+y*3.6f);
                    sample.height=(.21f+.065f*sample.patch+.08f*(rng()-.5f))*(winter?.73f:1.f);
                    // Spring has blooming beds in spatially coherent patches.
                    // Off/summer/winter retain the exact original RNG and blade geometry.
                    const float bed=spring ? Smooth((.5f+.28f*std::sin(x*.91f+std::sin(z*.82f))+
                        .22f*std::cos(z*1.48f-x*.51f)-.36f)*2.8f) : 0.f;
                    sample.flower=rng()<(spring ? .035f+.47f*bed : .009f*133/clumps) && !winter;
                    sample.angle=6.283185f*rng();
                    sample.dx = std::cos(sample.angle);
                    sample.dz = std::sin(sample.angle);
                    sample.state = rng.state;
                    sample.prepared = true;
                }
                const auto& traits = plants.Blades(sample, blades);
                const float patch = sample.patch, height = sample.height, angle = sample.angle;
                const bool flower = sample.flower;
                float a=x*1.45f+y*.52f-4.6f*t+.55f*std::sin(y*2.1f+x*.64f-t*1.3f)+
                        .32f*std::sin(y*4.8f-t*2);
                float gust=Square(.5f+.5f*std::sin(a))*(.77f+.23f*std::sin(t*2+y+x*.6f));
                float flutter=std::sin(x*6.6f+y*5.4f-t*9.2f);
                V wind{force.x+.12f+.94f*gust+.105f*flutter+.10f*std::sin(x*2.3f+y*1.7f-5*t),0,
                       force.z-.23f*gust-.145f*std::cos(a+y*2.1f)-.08f*std::sin(x*9-y*7-t*6)};
                float shade=settings.light*(1-.22f*press)*(1-shadow);
                float widthScale=(tier==1?1.47f:tier==2?1.05f:.89f)*(1+lod*1.59f)*fade/densityLOD;
                // Keep the full foreground, the player's contact area and the swept trail
                // identical. Redistribute only the existing one-triangle silhouettes.
                // A smooth footprint avoids the old change from meadow to isolated tufts.
                float cover = Smooth((distance - std::max(curveLimit, 3.5f)) * .32f) *
                              Smooth((px*px + pz*pz - 4.f) * .2f);
                if (force.x != 0.f || force.z != 0.f || press != 0.f) cover = 0.f;
                const bool curve = distance < curveLimit;
                const float detail = curve ? Smooth((curveLimit - distance) * 1.5f) : 0.f;
                const auto flowerLOD = FlowerLOD(distance, px*px + pz*pz);
                const int discVertices = flowerLOD == BloomLOD::Detailed ? 10 : flowerLOD == BloomLOD::Medium ? 4 : 3;
                for (int j=0;j<blades;++j) {
                    bool bloom=flower && j<2 && distance<9 &&
                        (!spring || j==0 || distance<3.45f || px*px+pz*pz<2.25f);
                    int cost=(curve?3:1)+(bloom?(spring?FlowerTriangles(flowerLOD):5):0);
                    const auto& blade = traits[j];
                    const V dir{ blade.dx, 0, blade.dz };
                    const float scatter = blade.scatter;
                    V base=p+dir*(scatter*(bloom?.104f:.052f));
                    float fill = bloom ? 0.f : cover;
                    const float bladeCoverage=BladeCoverage(blades,j,fill,seed+uint32_t(i));
                    if (bladeCoverage <= 0.f) continue;
                    if (fill > 0.f) {
                        // Vary the reach without consuming another random value. Only
                        // spread a blade within its own ground triangle, never onto a road.
                        V spreadBase = base + dir * (.105f + .22f * scatter);
                        if (plane->Contains(spreadBase.x,spreadBase.z)) base = Mix(base,spreadBase,fill);
                    }
                    if (spring && !plane->Contains(base.x,base.z)) base=p;
                    base.y=plane->Y(base.x,base.z)-.01f;
                    if (checkCover && KokiriRoadExcluded(base)) continue;
                    float h=height*(bloom?1.42f:blade.height);
                    if (spring && !bloom) h*=.57f;
                    V bend=wind+dir*blade.bend;
                    float vertical=1/std::sqrt(1+.74f*Sq(bend));
                    V shift=bend*(h*.96f*vertical);
                    V top=base+shift+up*(h*vertical);
                    float width=blade.width*widthScale;
                    // Compensate for the gradually thinned outer silhouettes.
                    // Keep RNG consumption identical even for a faded-out blade.
                    width *= (1.f + fill * 1.92f) * bladeCoverage;
                    if (bloom) width=(spring?.004f:.0025f)*widthScale;
                    float rotation=Dot(shift,camera.right)*4.5f*Sat(.45f-camera.forward.y);
                    V edge=(camera.right-camera.up*rotation)*(width/std::sqrt(1+rotation*rotation));
                    if (checkCover && (KokiriRoadExcluded(base-edge) || KokiriRoadExcluded(base+edge))) continue;
                    float hue=Sat(.49f+.26f*patch+.53f*(blade.hue-.5f)+.19f*gust);
                    V c=Mix(low,high,hue)*(shade*(.9f-.15f*dir.z+.32f*gust+.05f*flutter));
                    Vertex tip{top,c*1.18f+V{.092f,.089f,.043f}*settings.light};
                    if (fill > 0.f) {
                        // Reduce sparkling in the sparse band and blend into the seasonal turf.
                        tip.color = Mix(tip.color, Mix(low,high,hue*.58f)*shade, fill*.67f);
                    }
                    // Reject the entire blade/stem and blossom, not an
                    // isolated triangle. The conservative footprint covers
                    // bent tips, width and petals without revealing closed holes.
                    if (nearGrotto) {
                        const float reach=std::sqrt(Square(shift.x)+Square(shift.z))+
                                          std::sqrt(Square(edge.x)+Square(edge.z))+(bloom?.11f:0.f);
                        if (GrottoExcluded(base,reach)) continue;
                    }
                    if (triangles+cost>cap) return false;
                    triangles+=cost;
                    Vertex left{base-edge,root}, right{base+edge,root};
                    if (curve) {
                        V mid=Mix((base+top)*.5f,base+shift*(.29f+.105f*press)+
                                  up*(h*(.51f*vertical+.086f)),detail);
                        V pigment=c*.84f+V{.034f,.045f,.024f}*settings.light;
                        V coarse=Mix(root,c,.29f);
                        left.color=right.color=Mix(coarse,root,detail);
                        pigment=Mix((coarse+tip.color)*.5f,pigment,detail);
                        V side=edge*(.5f+.17f*detail);
                        Vertex l{mid-side,pigment}, r{mid+side,pigment};
                        emit(left,right,l);
                        emit(right,r,l);
                        emit(l,r,tip);
                    } else {
                        left.color=Mix(root,c,.29f);
                        right.color=left.color;
                        emit(left,right,tip);
                    }
                    if (bloom && spring) {
                        // Preserve the original rounded, cupped flower in
                        // the foreground. Medium petals use a pointed quad,
                        // distant ones a single broad tapered petal. Both
                        // retain the five-lobed silhouette and yellow disc.
                        const V colors[]={{.98f,.90f,.96f},{.98f,.58f,.72f},{.86f,.72f,1.f},
                                          {1.f,.86f,.32f},{1.f,.98f,.87f}};
                        const V petal=colors[Hash(seed/3u)%5]*shade;
                        const V center=V{1.f,.68f,.13f}*shade;
                        const float size=(.063f+.026f*hue)*Smooth(9-distance)*fade;
                        const float turn=angle+j*2.399963f;
                        auto point=[&](V axis,V side,float along,float across,float lift) {
                            const V q=(axis*along+side*across)*size;
                            return top+q+V{0,lift*size+.23f*q.x-.18f*q.z,0};
                        };
                        // Two trig evaluations per flower instead of 10 for
                        // petals and another 20 for the close center disc.
                        // The turn is still deterministic for each blade.
                        const V firstAxis{std::cos(turn),0,std::sin(turn)};
                        auto rotate=[](V axis,float c,float s) {
                            return V{c*axis.x-s*axis.z,0,s*axis.x+c*axis.z};
                        };
                        V axis=firstAxis;
                        for (int k2=0;k2<5;++k2) {
                            const V side{-axis.z,0,axis.x};
                            const V foot=point(axis,side,.20f,0,.04f);
                            const V leftTip=point(axis,side,.91f,-.28f,.25f);
                            const V tipPos=point(axis,side,1.07f,0,.30f);
                            const V rightTip=point(axis,side,.91f,.28f,.25f);
                            if (flowerLOD==BloomLOD::Detailed) {
                                const V petalMid=point(axis,side,.64f,0,.10f);
                                const V left=point(axis,side,.57f,-.34f,.14f);
                                const V right=point(axis,side,.57f,.34f,.14f);
                                const std::array<V,6> rim{foot,left,leftTip,tipPos,rightTip,right};
                                for (int k3=0;k3<6;++k3) {
                                    const int n=(k3+1)%6;
                                    const V c0=k3==0?petal*.74f:petal*1.04f;
                                    const V c1=n==0?petal*.74f:petal*1.04f;
                                    emit(Vertex{petalMid,petal*.94f},Vertex{rim[k3],c0},Vertex{rim[n],c1});
                                }
                            } else if (flowerLOD==BloomLOD::Medium) {
                                emit(Vertex{foot,petal*.74f},Vertex{leftTip,petal},Vertex{rightTip,petal});
                                emit(Vertex{leftTip,petal},Vertex{tipPos,petal*1.04f},Vertex{rightTip,petal});
                            } else {
                                // Slightly shorter, broad tip for a rounded
                                // color lobe rather than a skinny spike.
                                const V left=point(axis,side,.94f,-.39f,.22f);
                                const V right=point(axis,side,.94f,.39f,.22f);
                                emit(Vertex{foot,petal*.82f},Vertex{left,petal*1.04f},Vertex{right,petal});
                            }
                            axis=rotate(axis,.3090169944f,.9510565163f);
                        }
                        const V disc=top+V{0,size*.18f,0};
                        const float c=discVertices==10?.8090169944f:discVertices==4?0.f:-.5f;
                        const float sn=discVertices==10?.5877852523f:discVertices==4?1.f:.8660254038f;
                        axis=firstAxis;
                        for (int k2=0;k2<discVertices;++k2) {
                            const V next=(k2+1==discVertices)?firstAxis:rotate(axis,c,sn);
                            const V v0=point(axis,{},.27f,0,.13f);
                            const V v1=point(next,{},.27f,0,.13f);
                            emit(Vertex{disc,center*1.08f},Vertex{v0,center},Vertex{v1,center});
                            axis=next;
                        }
                    } else if (bloom) {
                        V petal=(seed%3==0?V{1,.99f,.88f}:seed%3==1?V{1,.74f,.14f}:
                                 settings.season==3?V{1,.62f,.8f}:V{.66f,.60f,1})*shade;
                        float size=(.016f+.013f*hue)*Smooth(9-distance)*fade;
                        V axis=camera.right*size, other=camera.up*size;
                        for (int j2=0;j2<5;++j2) {
                            V end=top+axis*.82f;
                            emit(Vertex{top,petal*.8f},Vertex{end-other*.44f,petal},Vertex{end+other*.44f,petal});
                            V next=axis*.309017f+other*.951057f;
                            other=other*.309017f-axis*.951057f;
                            axis=next;
                        }
                    }
                }
            }
            return true;
        });
        return understory + triangles + DrawDistant(camera, s, t, emit);
    }
};
} // namespace Fast::FieldGrass
