#pragma once

#include "fast/FieldWater.h"
#include "fast/FieldMovingLights.h"
#include "fast/FieldEnvironmentStrength.h"

#include <array>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <vector>

// Outdoor fog is an optional deferred effect. Build a small, bounded receiver
// height field from actual scoped room draws and water boxes. The field is
// transient, reconstructed every frame; only short, world-space motion history
// survives frame resets. No collision pointers or actor objects enter Fast3D.
namespace Fast::FieldFog {
inline constexpr float Extent = 64.f;
inline constexpr unsigned Size = FieldWater::FogTile;
inline constexpr float Cell = Extent / Size;
inline constexpr unsigned MaxTriangles = 8192;
inline constexpr unsigned MaxRasterCells = 220000;
inline constexpr unsigned HistoryTicks = 48;
inline constexpr unsigned MaxNearTriangles = 256;
inline constexpr unsigned MaxNearCells = 24000;

struct Point {
    float x, y, z; // renderer east, north, up (one tile = 60 game units)
};

struct Capture {
    struct Sample {
        Point p{};
        uint32_t tick = 0;
    };
    struct Pulse {
        Point p{};
        uint32_t tick = 0;
        float strength = 0;
    };
    // Cavern-only scratch. The uploaded tile still has four channels.
    struct WallColumn {
        float low = 1100.f, high = -1100.f, weight = 0.f;
    };
    // One bit per height sample, private to the CPU capture. Avoid lifting a
    // broad deck to the top of a sub-cell rail in alternating diagonal cells.
    std::bitset<Size * Size> narrowTop;
    std::vector<WallColumn> walls;
    unsigned wallCells = 0;
    FieldWater::Batch batch;
    FieldWater::MovingLights moving;
    bool open = false, closed = false, scoped = false, playerReady = false, hasCamera = false;
    bool historyValid = false, cold = false, cavern = false;
    unsigned missingFrames = 0;
    uint32_t tick = 0, previousTick = 0, sceneKey = 0, motionTick = 0;
    unsigned game = 0, triangles = 0, rasterCells = 0, sampleCount = 0;
    unsigned waterBoxes = 0, nextBound = 0, nearTriangles = 0, nearCells = 0;
    Point player{}, previous{}, origin{};
    FieldWater::Pool pendingPool{};
    bool pendingIce = false;
    std::array<uint8_t,4> lightFields{};
    std::array<float,16> projection{};
    std::array<Sample,HistoryTicks> trail{};
    std::array<Pulse,4> pulses{};
    // Optional effects share the fog color/depth snapshot. The fourth channels
    // are written only on the final fog draw, never in the water/footprint ABI.
    unsigned environment = 0;
    float strength = 0.f, clock = 0.f;
    unsigned season = 4;
    unsigned courtyardSlots = 0;
    bool courtyard = false, storm = false, strikeActive = false;
    float heightScale = 1.f;
    float stormX = 0.f, stormY = 1.f;
    // Integrate wind on the simulation clock. Changing wind must not shift
    // the whole noise field by the absolute uptime of the level.
    float driftX = 0.f, driftY = 0.f;
    uint32_t driftTick = 0;
    unsigned pulseIndex = 0;
    bool lastPulseValid = false;
    uint32_t lastPulseTick = 0;

    void ResetHistory() {
        historyValid = false;
        driftX = driftY = 0.f;
        driftTick = tick;
        strikeActive = false;
        sampleCount = 0;
        pulseIndex = 0;
        pulses = {};
        lastPulseValid = false;
    }

    void ResetScope() {
        open = closed = scoped = playerReady = hasCamera = false;
        triangles = rasterCells = waterBoxes = nextBound = nearTriangles = nearCells = 0;
        environment = 0;
        storm = false;
        heightScale = 1.f;
        moving = {};
        strength = clock = 0.f;
        season = 4;
        courtyard = false;
        courtyardSlots = 0;
        lightFields.fill(0);
        batch.Reset();
        batch.params = {};
        batch.fogGrid.clear();
        narrowTop.reset();
        walls.clear();
        wallCells = 0;
    }

    void FrameReset() {
        if (scoped) missingFrames=0;
        else if (++missingFrames>=3) { ResetHistory(); missingFrames=3; }
        ResetScope();
    }

    void Begin(uint16_t amounts,uint32_t logicTick) {
        // If a frame lacked the preceding valid outdoor capture, a new scope
        // will start without a stale trail (entrance/cutscene/setting changes).
        ResetScope();
        tick = logicTick;
        if ((amounts & 255u) == 0u) {
            ResetHistory();
            return;
        }
        open = true;
        batch.seconds = float(tick % 240000u) * .05f;
        batch.params.wetness[0] = float(amounts & 255u) / 255.f;
        batch.params.wetness[1] = float(amounts >> 8) / 255.f;
        batch.reflect = false;
        batch.lightMode = false;
        batch.light = 1.f;
    }

    void Player(uint16_t x, uint32_t yz) {
        if (!open || scoped) return;
        player = {float(int16_t(x))/60.f, -float(int16_t(yz))/60.f, float(int16_t(yz >> 16))/60.f};
        playerReady = true;
    }

    static float DistanceSquared(Point a,Point b) {
        const float dx=a.x-b.x,dy=a.y-b.y,dz=a.z-b.z;
        return dx*dx+dy*dy+dz*dz;
    }

    void Context(unsigned sourceGame,uint32_t identity) {
        const unsigned strike = (sourceGame & FIELD_STORM_MASK) >> FIELD_STORM_SHIFT;
        const unsigned reduction = (sourceGame & FIELD_FOG_HEIGHT_MASK) >> FIELD_FOG_HEIGHT_SHIFT;
        const bool directional = (sourceGame & FIELD_FOG_STORM) != 0;
        sourceGame &= ~(FIELD_STORM_MASK | FIELD_FOG_HEIGHT_MASK | FIELD_FOG_STORM);
        // 0/1: ordinary OoT/MM; 2/3: outdoor winter; 6: OoT Ice Cavern.
        if (!open || !playerReady || scoped || (sourceGame > 3u && sourceGame != 6u)) return;
        batch.light = 1.f + float(strike) / 31.f;
        const bool newCold=(sourceGame & 2u)!=0;
        const bool newCavern=sourceGame==6u;
        sourceGame &= 1u;
        const bool continuation=historyValid && newCold==cold && newCavern==cavern &&
            sourceGame==game && identity==sceneKey && tick>=previousTick &&
            tick-previousTick<=HistoryTicks && DistanceSquared(player,previous)<36.f;
        if (!continuation) {
            ResetHistory();
            motionTick=tick;
        }
        heightScale = newCavern ? 1.f : .01f * float(100u - std::min(reduction, 65u));
        storm = !newCavern && directional && strike;
        if (!storm)
            strikeActive = false;
        game=sourceGame;
        cold=newCold;
        cavern=newCavern;
        sceneKey=identity;
        if (!continuation || tick!=previousTick) {
            unsigned n=0;
            for (unsigned i=0;i<sampleCount;++i)
                if (tick-trail[i].tick<HistoryTicks) trail[n++]=trail[i];
            sampleCount=n;
            if (continuation && DistanceSquared(player,previous)>.0016f) {
                motionTick=tick;
                if (sampleCount<trail.size()) trail[sampleCount++]={previous,previousTick};
            }
            previous=player;
            previousTick=tick;
        }
        historyValid=true;
        scoped=true;
        // Snap map origin to a texel grid: wind and interaction never swim
        // with the camera. Heights have a weighted validity channel.
        origin={std::floor((player.x-Extent*.5f)/Cell)*Cell,
                std::floor((player.y-Extent*.5f)/Cell)*Cell, player.z};
        batch.params.wetness[2]=origin.x;
        batch.params.wetness[3]=origin.y;
        batch.fogGrid.assign(Size*Size,{0.f,0.f,0.f,0.f});
        if (cavern)
            walls.resize(Size * Size);
    }

    bool Capturing() const { return open && scoped; }

    void Environment(uint16_t flags, uint32_t data) {
        const unsigned profile = (data >> 16) & 255u;
        const unsigned percent = data >> 24;
        if (!Capturing() || environment || moving.groups || (!storm && !(flags & (1023u | FIELD_EMITTER_MASK))) ||
            (cavern && (flags & (1020u | 2048u))) || profile > 4 || percent == 0 || percent > 100)
            return;
        environment = flags & 1023u;
        moving.groups = flags & FIELD_EMITTER_MASK;
        season = profile;
        strength = float(percent) * .01f;
        clock = float(data & 65535u) / 65536.f;
        courtyard = game == 1u && (flags & 2048u) && (environment & 1u);
        if (flags & 1024u)
            batch.params.wetness[0] = 0.f;
    }

    void SetEffectStrength(const std::array<float, 16>& values) {
        if (!Capturing())
            return;
        batch.shelter.effectStrength = values;
    }

    void WeatherWind(int x, int z) {
        if (!closed || !scoped || cavern || !Mist() || tick == driftTick)
            return;
        const float dt = .05f * float(std::min(tick - driftTick, 3u));
        driftTick = tick;
        const float gust = .24f * std::sin(.87f * batch.seconds) + .12f * std::sin(1.83f * batch.seconds);
        const float scale = .018f * dt * batch.params.wetness[1];
        driftX -= (std::clamp(x * .011f, -1.7f, 1.7f) + gust) * scale;
        driftY -= (std::clamp(-z * .011f, -1.7f, 1.7f) - gust * .36f) * scale;
    }

    bool Mist() const {
        return batch.params.wetness[0] > 0.f;
    }

    // With mist switched off the first eligible perspective draw supplies
    // everything the screen pass needs. Water uses the native box packets.
    bool NeedsGeometry() const {
        return Capturing() && Mist();
    }
    bool NeedsCameraOrGeometry() const {
        return Capturing() && (!hasCamera || Mist());
    }

    // Native MM Z2_TOWN, in east/north/up coordinates. The door is at
    // (1100, 2020, 200), the back wall at north 2000 and the side walls
    // at east 800/1400. Keep the pools inside the walls, clear of the gate.
    void CourtyardLights() {
        if (!courtyard || batch.shelter.effectStrength[0] <= 0.f)
            return;
        const float night = std::clamp((std::abs(clock - .5f) - .222f) * 12.f, 0.f, 1.f) * std::sqrt(strength);
        if (night <= 0.f)
            return;
        constexpr Point anchors[] = {
            { 962.f, 1932.f, 322.f }, { 1238.f, 1932.f, 322.f }, { 879.f, 1535.f, 320.f }, { 1321.f, 1535.f, 320.f }
        };
        unsigned count = 0;
        for (const auto& p : anchors) {
            const Point q{ p.x / 60.f, p.y / 60.f, p.z / 60.f };
            const float gain = night * std::clamp((24.f - std::sqrt(DistanceSquared(q, player))) * .25f, 0.f, 1.f);
            if (gain <= 0.f)
                continue;
            unsigned slot = 4;
            float overlap = 1.f;
            for (unsigned i = 0; i < 4; ++i) {
                if (!LightValid(i)) {
                    if (slot == 4)
                        slot = i;
                    continue;
                }
                const auto* lamp = batch.params.lightPosition[i];
                // Fade to an existing emitter instead of switching abruptly
                // as a carried light crosses the 105-unit overlap radius.
                const float d = std::sqrt(DistanceSquared(q, { lamp[0], lamp[1], lamp[2] }));
                overlap = std::min(overlap, std::max(0.f, d - .75f));
            }
            if (overlap <= 0.f)
                continue;
            // Reserve coverData[10..13] in the environment draw for the four
            // fixed lamps. Tatl and other actors can fill every native slot.
            auto* fixed = &batch.shelter.top[36 + 4 * count++];
            fixed[0] = q.x;
            fixed[1] = q.y;
            fixed[2] = q.z;
            fixed[3] = gain * overlap;
            // Reuse only unclaimed slots for the mist and rain response.
            if (slot == 4)
                continue;
            auto* lamp = batch.params.lightPosition[slot];
            auto* rgb = batch.params.lightColor[slot];
            lamp[0] = q.x;
            lamp[1] = q.y;
            lamp[2] = q.z;
            lamp[3] = 3.5f;
            rgb[0] = fixed[3];
            rgb[1] = fixed[3] * .56f;
            rgb[2] = fixed[3] * .21f;
            lightFields[slot] = 7u;
            courtyardSlots |= 1u << slot;
        }
        batch.shelter.origin[3] = float(count);
    }

    void Emitter(unsigned field, uint16_t lo, uint32_t payload, float t) {
        if (closed && scoped && hasCamera) {
            if (field == FIELD_EMITTER_COLOR) {
                unsigned index = 10u;
                const unsigned kind = lo & FIELD_EMITTER_MASK;
                if (kind == FIELD_EMITTER_MAGIC)
                    index = 11u;
                if (kind == FIELD_EMITTER_FAIRY)
                    index = 12u;
                if (kind == FIELD_EMITTER_FORM)
                    index = 13u;
                const unsigned gain = unsigned(float(payload & 255u) * batch.shelter.effectStrength[index] + .5f);
                payload = (payload & ~255u) | gain;
            }
            moving.Read(field, lo, payload, t, batch.params);
        }
    }

    template <typename Rain> void IlluminateRain(Rain& rain) const {
        if (!closed)
            return;
        rain.moving = moving;
        rain.movingStrength = strength;
        rain.batch.light = std::max(rain.batch.light, batch.light);
        if (!(environment & 1u) || batch.shelter.effectStrength[0] <= 0.f)
            return;
        auto lamps = batch.params;
        for (auto& lamp : lamps.lightPosition)
            lamp[3] += (std::min(12.f, lamp[3] * 2.55f) - lamp[3]) * strength * batch.shelter.effectStrength[0];
        rain.Lamps(lamps, lightFields, batch.light);
    }

    void Light(unsigned field,unsigned slot,uint32_t value) {
        if (!Capturing() || slot>=4u || field<31u || field>33u) return;
        float* p=batch.params.lightPosition[slot];
        float* c=batch.params.lightColor[slot];
        if (field==31u) {
            p[0]=float(int16_t(value>>16))/60.f;
            p[2]=float(int16_t(value))/60.f;
        } else if (field==32u) {
            p[1]=-float(int16_t(value>>16))/60.f;
            p[3]=std::min(12.f,float(uint16_t(value))/60.f);
        } else {
            c[0]=float((value>>16)&255u)/255.f;
            c[1]=float((value>>8)&255u)/255.f;
            c[2]=float(value&255u)/255.f;
        }
        lightFields[slot] |= uint8_t(1u << (field-31u));
    }

    bool LightValid(unsigned slot) const {
        return scoped && slot<4 && lightFields[slot]==7u && batch.params.lightPosition[slot][3]>0.f;
    }

    bool HasLights() const {
        if (!Mist())
            return false;
        for (unsigned i=0;i<4;++i) if (LightValid(i)) return true;
        return false;
    }

    void CopyLights(FieldWater::Uniforms& dst) const {
        if (!scoped || !Mist())
            return;
        for (unsigned i=0;i<4;++i) if (LightValid(i)) {
            std::copy_n(batch.params.lightPosition[i],4,dst.lightPosition[i]);
            std::copy_n(batch.params.lightColor[i], 3, dst.lightColor[i]);
        }
    }

    struct RGB { float r=0,g=0,b=0; };
    RGB VertexLight(Point p) const {
        RGB rgb;
        for (unsigned i=0;i<4;++i) if (LightValid(i)) {
            const auto* lamp=batch.params.lightPosition[i];
            const float d2=DistanceSquared(p,{lamp[0],lamp[1],lamp[2]});
            if (d2>=lamp[3]*lamp[3]) continue;
            const float falloff=1.f-std::sqrt(d2)/lamp[3];
            const float gain=falloff*falloff*.52f;
            const auto* c=batch.params.lightColor[i];
            rgb.r+=c[0]*gain;
            rgb.g+=c[1]*gain;
            rgb.b+=c[2]*gain;
        }
        return rgb;
    }

    void MagicPulse(uint16_t strength,uint32_t eventTick) {
        if (!Capturing() || !strength || eventTick>tick || tick-eventTick>=HistoryTicks ||
            (lastPulseValid && eventTick<=lastPulseTick)) return;
        pulses[pulseIndex++%pulses.size()]={player,eventTick,std::min(1.f,float(strength)/255.f)};
        lastPulseValid=true;
        lastPulseTick=eventTick;
    }

    void SetCell(unsigned x, unsigned y, float h, bool water, bool narrow = false) {
        const unsigned index = y * Size + x;
        auto& c = batch.fogGrid[index];
        // An indoor ceiling can cover the entire floor in a top-down map.
        // Prefer terrain near the player's level when the two overlap.
        if (cavern && c[2] > 0.f && h != c[0] && std::max(h, c[0]) > player.z + 2.f) {
            if (std::abs(h - player.z) < std::abs(c[0] - player.z))
                c = { h, water ? 1.f : 0.f, 1.f, 0.f };
            return;
        }
        // A narrow surface alone still supports mist. Where a wider dry
        // floor exists in the same height layer, use it in either draw order.
        // Keep the highest surface across cliffs, water and stacked floors.
        bool wins = c[2] == 0.f || h > c[0] || (h == c[0] && water);
        if (!cavern && !water && c[2] > 0.f && c[1] == 0.f && narrowTop[index] != narrow) {
            const float wide = narrow ? c[0] : h;
            const float thin = narrow ? h : c[0];
            // A rail, stall brace or pillar cap must not replace a broad
            // nearby floor. A truly occupied upper crossing still wins.
            if (std::abs(h - c[0]) <= 1.25f ||
                (thin > wide && std::abs(wide - player.z) <= 1.5f &&
                 std::abs(thin - player.z) > std::abs(wide - player.z) + .65f))
                wins = !narrow;
        }
        // Wide overhead portal geometry must not replace a floor around the
        // player. Preserve narrow raised crossings and water/cliff behavior.
        // The decision is symmetric in submission order.
        if (!cavern && !water && c[2] > 0.f && c[1] == 0.f && !narrow && !narrowTop[index] &&
            std::max(h, c[0]) > player.z + 2.5f && std::abs(std::min(h, c[0]) - player.z) <= 1.25f)
            wins = h < c[0];
        if (wins) {
            c={h,water?1.f:0.f,1.f,0.f};
            narrowTop[index] = narrow;
        }
    }

    struct Bounds { int x0,y0,x1,y1; };
    Bounds GridBounds(float xmin,float ymin,float xmax,float ymax) const {
        // Defensive clamp before float-to-int conversion (corrupt vertex data).
        auto coord=[](float p,float o) {
            return std::clamp((p-o)/Cell-.5f,-2.f,float(Size+1));
        };
        return {std::max(0,int(std::ceil(coord(xmin,origin.x)))),
                std::max(0,int(std::ceil(coord(ymin,origin.y)))),
                std::min(int(Size)-1,int(std::floor(coord(xmax,origin.x)))),
                std::min(int(Size)-1,int(std::floor(coord(ymax,origin.y))))};
    }

    bool Spend(const Bounds& b) {
        if (b.x1<b.x0 || b.y1<b.y0) return false;
        const unsigned cost=unsigned(b.x1-b.x0+1)*unsigned(b.y1-b.y0+1);
        if (cost>MaxRasterCells-rasterCells) return false;
        rasterCells+=cost;
        return true;
    }

    void WaterBounds(unsigned field,uint16_t extent,int32_t value) {
        if ((!Mist() && !(environment & 4u)) || !Capturing() || waterBoxes >= 32 || value < -32768 || value > 32767)
            return;
        if (field==34) {
            pendingPool.y=float(value);
            pendingIce=cold && (extent & 1u);
            nextBound=35;
        } else if (field==35 && nextBound==35 && extent) {
            pendingPool.x=float(value);
            pendingPool.width=float(extent);
            nextBound=36;
        } else {
            if (field==36 && nextBound==36 && extent) {
                pendingPool.z=float(value);
                pendingPool.depth=float(extent);
                ++waterBoxes;
                const float h=pendingPool.y/60.f;
                if (std::abs(h-player.z)<12.f) {
                    const Bounds b=GridBounds(pendingPool.x/60.f,
                        -(pendingPool.z+pendingPool.depth)/60.f,(pendingPool.x+pendingPool.width)/60.f,-pendingPool.z/60.f);
                    if (Spend(b)) for (int y=b.y0;y<=b.y1;++y) for (int x=b.x0;x<=b.x1;++x)
                        SetCell(unsigned(x),unsigned(y),h,!pendingIce);
                }
            }
            nextBound=0;
        }
    }

    // Near-vertical faces have almost zero projected area. Follow both
    // sides of each projected edge so the real base and top bound the vapor.
    // Cap this work independently and charge it to the shared raster budget.
    void AddWall(Point a, Point b, Point c) {
        constexpr float radius = 1.1f;
        constexpr unsigned limit = MaxRasterCells / 6;
        if (wallCells >= limit)
            return;
        const Bounds box = GridBounds(std::min({ a.x, b.x, c.x }) - radius, std::min({ a.y, b.y, c.y }) - radius,
                                      std::max({ a.x, b.x, c.x }) + radius, std::max({ a.y, b.y, c.y }) + radius);
        if (box.x0 > box.x1 || box.y0 > box.y1)
            return;
        const unsigned cost = unsigned(box.x1 - box.x0 + 1) * unsigned(box.y1 - box.y0 + 1);
        if (cost > limit - wallCells || !Spend(box))
            return;
        wallCells += cost;
        ++triangles;
        auto edge = [&](Point start, Point end) {
            const float dx = end.x - start.x, dy = end.y - start.y;
            const float inverse = 1.f / std::max(.000001f, dx * dx + dy * dy);
            for (int y = box.y0; y <= box.y1; ++y) {
                const float py = origin.y + (float(y) + .5f) * Cell - start.y;
                for (int x = box.x0; x <= box.x1; ++x) {
                    const float px = origin.x + (float(x) + .5f) * Cell - start.x;
                    const float t = std::clamp((px * dx + py * dy) * inverse, 0.f, 1.f);
                    const float u = px - t * dx, v = py - t * dy;
                    const float strength = 1.f - (u * u + v * v) / (radius * radius);
                    if (strength <= 0.f)
                        continue;
                    const float z = start.z + t * (end.z - start.z);
                    auto& wall = walls[unsigned(y) * Size + unsigned(x)];
                    wall.low = std::min(wall.low, z);
                    wall.high = std::max(wall.high, z);
                    wall.weight = std::max(wall.weight, strength);
                }
            }
        };
        edge(a, b);
        edge(b, c);
        edge(c, a);
    }

    void FinishWalls() {
        // In profile 5 only, negative green encodes the wall's vertical
        // reach above the floor. Positive green still marks open water.
        for (size_t i = 0; i < walls.size(); ++i) {
            const auto& wall = walls[i];
            auto& cell = batch.fogGrid[i];
            if (wall.weight <= 0.f || cell[1] > 0.f)
                continue;
            const bool floor = cell[2] > 0.f;
            const float base = floor ? cell[0] / cell[2] : wall.low;
            const float rise = std::min(6.f, wall.high - base);
            if (wall.low > base + .65f || rise < .25f)
                continue;
            if (!floor) {
                cell[0] = base * wall.weight;
                cell[2] = wall.weight;
            }
            cell[1] = -rise * wall.weight * cell[2];
        }
    }

    template <typename V> static Point World(const V& v) { return {v.wx/60.f,-v.wz/60.f,v.wy/60.f}; }

    template <typename V> void Add(const V& a,const V& b,const V& c,bool nearOnly=false) {
        if (!Capturing() || !Mist() || triangles >= MaxTriangles)
            return;
        const Point p=World(a),q=World(b),r=World(c);
        auto valid=[](Point v) {
            return std::isfinite(v.x+v.y+v.z) &&
                std::abs(v.x)<1100.f && std::abs(v.y)<1100.f && std::abs(v.z)<1100.f;
        };
        if (!valid(p)||!valid(q)||!valid(r)) return;
        if (std::min({p.z,q.z,r.z})>player.z+8.f || std::max({p.z,q.z,r.z})<player.z-12.f) return;
        const float ux=q.x-p.x,uy=q.y-p.y,uz=q.z-p.z;
        const float vx=r.x-p.x,vy=r.y-p.y,vz=r.z-p.z;
        const float nx=uy*vz-uz*vy, ny=uz*vx-ux*vz, nz=ux*vy-uy*vx;
        if (cavern && !nearOnly && nx * nx + ny * ny > std::max(.00001f, 3.f * nz * nz)) {
            AddWall(p, q, r);
            return;
        }
        if (!(nz*nz>.00001f && nx*nx+ny*ny<=1.25f*nz*nz)) return;
        Bounds g=GridBounds(std::min({p.x,q.x,r.x}),std::min({p.y,q.y,r.y}),
                            std::max({p.x,q.x,r.x}),std::max({p.y,q.y,r.y}));
        if (nearOnly) {
            // A camera-clipped triangle may still support nearby fog. Never
            // let offscreen terrain consume the distant receiver budget.
            if (nearTriangles>=MaxNearTriangles || nearCells>=MaxNearCells) return;
            if (std::min({p.z,q.z,r.z})>player.z+1.5f ||
                std::max({p.z,q.z,r.z})<player.z-2.5f) return;
            // The third-person eye often sits behind the player. Cover
            // the bounded union of its neighborhood and the local feet,
            // rather than cutting off the ground at a four-tile radius.
            const float eyeX=hasCamera ? std::clamp(batch.params.eyeTime[0],player.x-7.f,player.x+7.f) : player.x;
            const float eyeY=hasCamera ? std::clamp(batch.params.eyeTime[1],player.y-7.f,player.y+7.f) : player.y;
            const Bounds local=GridBounds(std::min(player.x-5.f,eyeX-3.f),std::min(player.y-5.f,eyeY-3.f),
                                          std::max(player.x+5.f,eyeX+3.f),std::max(player.y+5.f,eyeY+3.f));
            g={std::max(g.x0,local.x0),std::max(g.y0,local.y0),
               std::min(g.x1,local.x1),std::min(g.y1,local.y1)};
            if (g.x1<g.x0 || g.y1<g.y0) return;
            const unsigned cost=unsigned(g.x1-g.x0+1)*unsigned(g.y1-g.y0+1);
            if (cost>MaxNearCells-nearCells) return;
            nearCells+=cost;
            ++nearTriangles;
        }
        if (!Spend(g)) return;
        ++triangles;
        const float inv=1.f/nz;
        // Minimum projected altitude = twice the area / longest edge.
        // Compare squared values so narrow caps need no per-cell square root.
        constexpr float width = .60f * Cell;
        const float wx = vx - ux, wy = vy - uy;
        const float longest = std::max({ ux * ux + uy * uy, vx * vx + vy * vy, wx * wx + wy * wy });
        const bool narrow = !cavern && nz * nz < width * width * longest;
        for (int y=g.y0;y<=g.y1;++y) for (int x=g.x0;x<=g.x1;++x) {
            const float px=origin.x+(float(x)+.5f)*Cell-p.x;
            const float py=origin.y+(float(y)+.5f)*Cell-p.y;
            const float u=(px*vy-py*vx)*inv;
            const float v=(ux*py-uy*px)*inv;
            if (u<-.0001f || v<-.0001f || u+v>1.0001f) continue;
            const float h=p.z+uz*u+vz*v;
            if (h>=player.z-(nearOnly?2.5f:12.f) && h<=player.z+(nearOnly?1.5f:8.f))
                SetCell(unsigned(x), unsigned(y), h, false, narrow);
        }
    }
    template <typename V> void AddNear(const V& a,const V& b,const V& c) { Add(a,b,c,true); }

    // Shoreline and wake have fixed local neighborhoods, not an unbounded
    // collision search or per-pixel CPU simulation.
    void Disturb(Point p,float radius,float strength,float ringRadius=0.f) {
        const Bounds b=GridBounds(p.x-radius,p.y-radius,p.x+radius,p.y+radius);
        if (b.x1<b.x0 || b.y1<b.y0) return;
        for (int y=b.y0;y<=b.y1;++y) for (int x=b.x0;x<=b.x1;++x) {
            auto& c=batch.fogGrid[y*Size+x];
            if (c[2]<=0.f || std::abs(c[0]-p.z)>2.3f) continue;
            const float dx=origin.x+(float(x)+.5f)*Cell-p.x;
            const float dy=origin.y+(float(y)+.5f)*Cell-p.y;
            float dist=std::sqrt(dx*dx+dy*dy);
            if (ringRadius>0.f) dist=std::abs(dist-ringRadius);
            float clear=std::clamp(1.f-dist/(ringRadius>0.f?.85f:radius),0.f,1.f);
            clear=clear*clear*(3.f-2.f*clear);
            c[3]=std::max(c[3],clear*strength);
        }
    }

    // Fill only isolated one-cell gaps between two fully rasterized,
    // same-medium neighbors with very similar heights. Never extrapolate
    // beyond the observed room or across a cliff/water edge. Partial
    // validity is weighted in the same way as the GPU's bilinear sampler;
    // partial cells cannot serve as inputs, so no directional flood-fill.
    void StitchNearReceiver() {
        const Bounds b=GridBounds(player.x-5.f,player.y-5.f,player.x+5.f,player.y+5.f);
        for (int y=std::max(1,b.y0);y<=std::min(int(Size)-2,b.y1);++y)
            for (int x=std::max(1,b.x0);x<=std::min(int(Size)-2,b.x1);++x) {
                auto& cell=batch.fogGrid[unsigned(y)*Size+unsigned(x)];
                if (cell[2]!=0.f) continue;
                auto stitch=[&](int dx,int dy) {
                    const auto& a=batch.fogGrid[unsigned(y-dy)*Size+unsigned(x-dx)];
                    const auto& z=batch.fogGrid[unsigned(y+dy)*Size+unsigned(x+dx)];
                    if (a[2]!=1.f || z[2]!=1.f || (a[1]>0.f)!=(z[1]>0.f) ||
                        std::abs(a[0]-z[0])>.50f) return false;
                    const float height=(a[0]+z[0])*.5f;
                    if (std::abs(height-player.z)>2.5f) return false;
                    constexpr float validity=.68f;
                    cell={height*validity,(a[1]+z[1])*.5f*validity,validity,(a[3]+z[3])*.5f};
                    return true;
                };
                if (!stitch(1,0)) stitch(0,1);
            }
    }

    void SuppressRaisedPropRidges() {
        if (cavern)
            return;
        // A thin raised isolated cell can produce a full vertical ramp
        // when the GPU bilinearly samples height. Replace it only when
        // paired broad dry neighbors prove a lower, continuous terrain.
        const auto& source = batch.fogGrid;
        const auto narrow = narrowTop;
        for (unsigned y=1;y+1<Size;++y) for (unsigned x=1;x+1<Size;++x) {
            const unsigned index=y*Size+x;
            const auto& high=source[index];
            if (!narrow[index] || high[2]!=1.f || high[1]!=0.f)
                continue;
            for (const unsigned delta : {1u,Size,Size-1,Size+1}) {
                const auto& a=source[index-delta];
                const auto& b=source[index+delta];
                if (narrow[index-delta] || narrow[index+delta] || a[2]!=1.f || b[2]!=1.f ||
                    a[1]!=0.f || b[1]!=0.f || std::abs(a[0]-b[0])>.35f)
                    continue;
                const float h=.5f*(a[0]+b[0]);
                if (high[0]-h>.35f && std::abs(h-player.z)<1.65f &&
                    std::abs(high[0]-player.z)>std::abs(h-player.z)+.30f) {
                    batch.fogGrid[index]={h,0.f,1.f,0.f};
                    narrowTop.reset(index);
                    break;
                }
            }
        }
    }

    void Close() {
        if (!Capturing()) { open=false; return; }
        closed=true;
        open=false;
        CourtyardLights();
        if (!Mist())
            return; // No triangle raster, openness scan, wakes or bank stitching.
        SuppressRaisedPropRidges();
        // Compute openness only for water cells. Fixed offsets avoid a
        // flood-fill and keep wider water thinner than banks.
        constexpr int d[8][2]={{-3,0},{3,0},{0,-3},{0,3},{-2,-2},{2,-2},{-2,2},{2,2}};
        for (unsigned y=0;waterBoxes && y<Size;++y) for (unsigned x=0;x<Size;++x) {
            auto& c=batch.fogGrid[y*Size+x];
            if (c[1]<=0.f) continue;
            unsigned banks=0;
            for (const auto& offset:d) {
                const int xx=int(x)+offset[0],yy=int(y)+offset[1];
                if (xx<0 || yy<0 || xx>=int(Size) || yy>=int(Size)) continue;
                const auto& other=batch.fogGrid[unsigned(yy)*Size+unsigned(xx)];
                banks+=other[2]>0.f && other[1]==0.f;
            }
            c[1]=1.f-.78f*float(banks)/8.f;
        }
        for (unsigned y = 0; waterBoxes && !cavern && y < Size; ++y)
            for (unsigned x = 0; x < Size; ++x) {
                auto& c = batch.fogGrid[y * Size + x];
                if (c[2] <= 0.f || c[1] != 0.f)
                    continue;
                unsigned neighbors = 0;
                for (const auto& offset : d) {
                    const int xx = int(x) + offset[0], yy = int(y) + offset[1];
                    if (xx < 0 || yy < 0 || xx >= int(Size) || yy >= int(Size))
                        continue;
                    const auto& other = batch.fogGrid[unsigned(yy) * Size + unsigned(xx)];
                    neighbors += other[1] > 0.f;
                }
                c[1] = -float(neighbors) / 8.f;
            }
        for (unsigned i=0;i<sampleCount;++i) {
            const float age=float(tick-trail[i].tick)*.05f;
            if (cold) {
                const float strength = .80f * std::exp(-age * 2.15f) * (1.f - age / 2.4f);
                if (strength > 0.f)
                    Disturb(trail[i].p, .95f + age * .24f, strength);
                continue;
            }
            // Push a broad shallow channel through the bank. Its edges
            // advect with the breeze while the grass slowly disappears again.
            const float u = age / 2.4f;
            const float strength = .99f * (1.f - u * u * (3.f - 2.f * u));
            Point p = trail[i].p;
            p.x += .18f * age;
            p.y -= .09f * age;
            Disturb(p, 1.12f + .28f * age, strength);
        }
        // A stationary player must not retain a permanent screen-sized hole.
        // The local wake relaxes between footsteps, while the visible trail
        // and attack pulses remain independently world-anchored.
        const float idle=float(tick-motionTick)*.05f;
        const float contact=.62f*std::max(0.f,1.f-idle/1.2f);
        if (cold && contact > 0.f)
            Disturb(player, 1.02f, contact);
        if (!cold && idle < 1.2f)
            Disturb(player, 1.16f, .96f * (1.f - idle / 1.2f));
        for (const auto& pulse:pulses) if (pulse.strength>0.f && tick>=pulse.tick && tick-pulse.tick<HistoryTicks) {
            const float age=float(tick-pulse.tick)*.05f;
            if (!cold) {
                // A swing displaces the intervening air as well as its front.
                const float travel = 1.f - std::exp(-age * 4.f);
                const float power = pulse.strength;
                Disturb(pulse.p, .85f + travel * (.8f + 1.6f * power), (.48f + .52f * power) * (1.f - age / 2.4f));
                continue;
            }
            const float ring=age*3.3f;
            Disturb(pulse.p,ring+1.f,pulse.strength*(1.f-age/2.4f),ring+.01f);
        }
        StitchNearReceiver();
        if (cavern)
            FinishWalls();
    }

    template <typename M,typename R,typename C>
    bool Camera(const M& p,float aspect,const R& view,const C& fog) {
        if (!Capturing()) return false;
        if (hasCamera) {
            for (unsigned i=0;i<4;++i) for (unsigned j=0;j<4;++j)
                if (projection[i*4+j]!=p[i][j]) return false;
            return Viewport(view);
        }
        if (!batch.Camera(p,aspect,view,fog)) return false;
        for (unsigned i=0;i<4;++i) for (unsigned j=0;j<4;++j) projection[i*4+j]=p[i][j];
        batch.params.fog[3]=cavern ? 5.f : cold ? 4.f : 3.f;
        hasCamera=true;
        return true;
    }

    template <typename R> bool Viewport(const R& view) const {
        return hasCamera && batch.params.viewport[0]==view.x && batch.params.viewport[1]==view.y &&
            batch.params.viewport[2]==view.width && batch.params.viewport[3]==view.height;
    }

    bool Ready() {
        if (!closed || !scoped || !hasCamera || (!storm && !environment && !moving.count && !triangles && !waterBoxes))
            return false;
        // coverData[0].xy and [1..8] are reserved for R2. The fog-only
        // upload shares neither roof data nor rain material uniforms.
        auto& extra = batch.shelter;
        extra.origin[2] = heightScale;
        extra.top[32] = driftX;
        extra.top[33] = driftY;
        unsigned effects = environment;
        if (storm && strength > 0.f) {
            if (!strikeActive) {
                // The native bolt spawns ahead of the camera. Hold this
                // bearing through the flash even if the player turns.
                const auto* f = batch.params.forwardLight;
                const auto* r = batch.params.rightX;
                float x = f[0] + .23f * r[0], y = f[1] + .23f * r[1];
                const float len = std::sqrt(std::max(.00001f, x * x + y * y));
                stormX = x / len;
                stormY = y / len;
                strikeActive = true;
            }
            extra.top[34] = stormX;
            extra.top[35] = stormY;
            effects |= 2048u;
        }
        if (!waterBoxes)
            effects &= ~4u;
        if (!LightValid(0) && !LightValid(1) && !LightValid(2) && !LightValid(3))
            effects &= ~1u;
        if (moving.count) {
            effects |= 1024u;
            moving.Pack(batch.shelter, batch.params);
        }
        // envLamps already shades these fixed sources. Merge with the
        // moving-emitter duplicate mask after Pack so each contributes once.
        if (courtyardSlots)
            extra.origin[1] = float(static_cast<unsigned>(extra.origin[1]) | courtyardSlots);
        if (!effects && !Mist())
            return false;
        if (effects) {
            batch.params.lightColor[0][3] = float(effects);
            batch.params.lightColor[1][3] = clock;
            batch.params.lightColor[2][3] = float(season);
            batch.params.lightColor[3][3] = strength;
        }
        for (unsigned i=0;i<4;++i) if (!LightValid(i)) batch.params.lightPosition[i][3]=0.f;
        // Private fullscreen triangle. No native geometry or depth changes.
        batch.vertices={{{-1.f,-1.f,0.f,1.f},{0.f,0.f,0.f},0.f},
                        {{3.f,-1.f,0.f,1.f},{0.f,0.f,0.f},0.f},
                        {{-1.f,3.f,0.f,1.f},{0.f,0.f,0.f},0.f}};
        return true;
    }
};
}
