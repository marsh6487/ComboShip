#pragma once

#include "fast/FieldWater.h"

#include <array>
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
    std::vector<WallColumn> walls;
    unsigned wallCells = 0;
    FieldWater::Batch batch;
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
    unsigned pulseIndex = 0;
    bool lastPulseValid = false;
    uint32_t lastPulseTick = 0;

    void ResetHistory() {
        historyValid = false;
        sampleCount = 0;
        pulseIndex = 0;
        pulses = {};
        lastPulseValid = false;
    }

    void ResetScope() {
        open = closed = scoped = playerReady = hasCamera = false;
        triangles = rasterCells = waterBoxes = nextBound = nearTriangles = nearCells = 0;
        lightFields.fill(0);
        batch.Reset();
        batch.params = {};
        batch.fogGrid.clear();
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
        sourceGame &= ~FIELD_STORM_MASK;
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
        for (unsigned i=0;i<4;++i) if (LightValid(i)) return true;
        return false;
    }

    void CopyLights(FieldWater::Uniforms& dst) const {
        if (!scoped) return;
        for (unsigned i=0;i<4;++i) if (LightValid(i)) {
            std::copy_n(batch.params.lightPosition[i],4,dst.lightPosition[i]);
            std::copy_n(batch.params.lightColor[i],4,dst.lightColor[i]);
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

    void SetCell(unsigned x,unsigned y,float h,bool water) {
        auto& c=batch.fogGrid[y*Size+x];
        // An indoor ceiling can cover the entire floor in a top-down map.
        // Prefer terrain near the player's level when the two overlap.
        if (cavern && c[2] > 0.f && h != c[0] && std::max(h, c[0]) > player.z + 2.f) {
            if (std::abs(h - player.z) < std::abs(c[0] - player.z))
                c = { h, water ? 1.f : 0.f, 1.f, 0.f };
            return;
        }
        if (c[2]==0.f || h>c[0] || (h==c[0] && water)) {
            c={h,water?1.f:0.f,1.f,0.f};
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
        if (!Capturing() || waterBoxes>=32 || value<-32768 || value>32767) return;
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
        if (!Capturing() || triangles>=MaxTriangles) return;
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
            if (nearTriangles>=128 || nearCells>=12000) return;
            if (std::min({p.z,q.z,r.z})>player.z+1.5f ||
                std::max({p.z,q.z,r.z})<player.z-2.5f) return;
            const Bounds local=GridBounds(player.x-4.f,player.y-4.f,player.x+4.f,player.y+4.f);
            g={std::max(g.x0,local.x0),std::max(g.y0,local.y0),
               std::min(g.x1,local.x1),std::min(g.y1,local.y1)};
            if (g.x1<g.x0 || g.y1<g.y0) return;
            const unsigned cost=unsigned(g.x1-g.x0+1)*unsigned(g.y1-g.y0+1);
            if (cost>12000-nearCells) return;
            nearCells+=cost;
            ++nearTriangles;
        }
        if (!Spend(g)) return;
        ++triangles;
        const float inv=1.f/nz;
        for (int y=g.y0;y<=g.y1;++y) for (int x=g.x0;x<=g.x1;++x) {
            const float px=origin.x+(float(x)+.5f)*Cell-p.x;
            const float py=origin.y+(float(y)+.5f)*Cell-p.y;
            const float u=(px*vy-py*vx)*inv;
            const float v=(ux*py-uy*px)*inv;
            if (u<-.0001f || v<-.0001f || u+v>1.0001f) continue;
            const float h=p.z+uz*u+vz*v;
            if (h>=player.z-(nearOnly?2.5f:12.f) && h<=player.z+(nearOnly?1.5f:8.f))
                SetCell(unsigned(x),unsigned(y),h,false);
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

    void Close() {
        if (!Capturing()) { open=false; return; }
        closed=true;
        open=false;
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
        if (!closed || !scoped || !hasCamera || (!triangles && !waterBoxes)) return false;
        for (unsigned i=0;i<4;++i) if (!LightValid(i)) batch.params.lightPosition[i][3]=0.f;
        // Private fullscreen triangle. No native geometry or depth changes.
        batch.vertices={{{-1.f,-1.f,0.f,1.f},{0.f,0.f,0.f},0.f},
                        {{3.f,-1.f,0.f,1.f},{0.f,0.f,0.f},0.f},
                        {{-1.f,3.f,0.f,1.f},{0.f,0.f,0.f},0.f}};
        return true;
    }
};
}
