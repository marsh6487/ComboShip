#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Fast::FieldGrass {

// Only full grass materials qualify. The two mixed road/grass textures, cliff
// sides, actor vegetation and every other scene deliberately stay out.
inline bool IsGround(std::string_view path) {
    if (path.starts_with("__OTR__")) path.remove_prefix(7);
    if (path.starts_with("@oot:")) path.remove_prefix(5);
    if (path.starts_with("alt/")) path.remove_prefix(4);
    constexpr std::string_view room = "scenes/shared/spot00_scene/";
    if (path == "custom/prelude/spot00_scene/s00_yuka_04_85D00") return true;
    if (!path.starts_with(room)) return false;
    path.remove_prefix(room.size());
    return path == "s00_yuka_01_78B00___Copie" || path == "s00_yuka_04_85D00" ||
           path == "spot00_sceneTex_01B398" || path == "spot00_sceneTex_01AB98";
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
class Ground {
    static constexpr int Radius = 21, Width = Radius*2+1;
    struct Entry { Plane plane; int next; };
    std::array<int,Width*Width> first{};
    std::vector<Entry> entries;
    int ox = 0, oz = 0, range = 0;

  public:
    void Begin(V eye, int distance) {
        ox = int(std::floor(eye.x));
        oz = int(std::floor(eye.z));
        range = std::min(distance+1, Radius);
        first.fill(-1);
        entries.clear();
    }
    void Add(V a, V b, V c) {
        if (!(Sq(a)<1.e8f && Sq(b)<1.e8f && Sq(c)<1.e8f)) return;
        V u=b-a, v=c-a;
        float det=u.x*v.z-u.z*v.x;
        if (std::abs(det)<1.e-6f) return;
        Plane p{a, v.z/det, -v.x/det, -u.z/det, u.x/det, 0, 0};
        p.slopeX = p.ux*u.y+p.vx*v.y;
        p.slopeZ = p.uz*u.y+p.vz*v.y;
        if (Square(p.slopeX)+Square(p.slopeZ) > .82f) return;
        int left = std::max(-range, int(std::floor(std::min({a.x,b.x,c.x})))-ox);
        int right = std::min(range, int(std::floor(std::max({a.x,b.x,c.x})))-ox);
        int top = std::max(-range, int(std::floor(std::min({a.z,b.z,c.z})))-oz);
        int bottom = std::min(range, int(std::floor(std::max({a.z,b.z,c.z})))-oz);
        for (int j=top; j<=bottom; ++j) {
            for (int i=left; i<=right; ++i) {
                if (entries.size()>=32768) return;
                int& head=first[(j+Radius)*Width+i+Radius];
                entries.push_back({p,head});
                head=int(entries.size())-1;
            }
        }
    }
    // A unit square plus slope, blade height and bend fit in this
    // conservative sphere. Reject a tile only if all its planes miss.
    bool Visible(int head, V cell, V eye, const Camera& camera) const {
        int tested=0;
        for (int i=head;i>=0 && ++tested<=32;i=entries[i].next) {
            const auto& plane=entries[i].plane;
            cell.y=plane.Y(cell.x+eye.x,cell.z+eye.z)-eye.y;
            float d=Dot(cell,camera.forward);
            if (d>=-1.5f && std::abs(Dot(cell,camera.right))<=(d+1.5f)*camera.tanX+1.5f &&
                std::abs(Dot(cell,camera.up))<=(d+1.5f)*camera.tanY+1.5f) return true;
        }
        return false;
    }
    const Plane* At(int head, float x, float z) const {
        const Plane* result=nullptr;
        int tested=0;
        for (int i=head; i>=0 && ++tested<=32; i=entries[i].next) {
            const auto& p=entries[i].plane;
            if (p.Contains(x,z) && (!result || p.Y(x,z)>result->Y(x,z))) result=&p;
        }
        return result;
    }
    template<class Fn> void Visit(Fn tile) const {
        // Nearest rings have priority even on an ultrawide camera.
        for (int r=0; r<=range; ++r) {
            for (int j=-r; j<=r; ++j) {
                int step=std::abs(j)==r ? 1 : 2*r;
                for (int i=-r; i<=r; i+=step) {
                    int head=first[(j+Radius)*Width+i+Radius];
                    if (head>=0 && !tile(ox+i,oz+j,head)) return;
                }
            }
        }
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

struct Meadow {
    bool active=false;
    int slot=0;
    Ground ground;
    Trail trail;
    Sample input;
    Settings settings;

    void ResetScope() { active=false; slot=0; }
    // Each field is a single self-contained command. Malformed or interrupted
    // sequences cannot read past a display list or into the next scene.
    bool Command(uint32_t w0, uint32_t w1) {
        int code=(w0>>16)&255;
        uint32_t lo=w0&65535;
        if (!code) {
            ResetScope();
            input.tick=w1;
            settings.density=std::clamp(int(lo&3),1,3);
            settings.distance=std::clamp(int((lo>>2)&31),6,20);
            settings.season=(lo>>7)&3;
            settings.paused=(lo&512)!=0;
        } else if (code!=slot) {
            ResetScope();
            return false;
        } else if (code<=4) {
            V point=V{float(int16_t(lo)),float(int16_t(w1>>16)),float(int16_t(w1))}*(1.f/60);
            if (code==1) input.eye=point;
            else if (code==2) input.player=point;
            else input.feet[code-3]=point;
        } else if (code==5) {
            settings.light=std::clamp(float(lo)/205.f,.34f,1.06f);
            trail.Push(input);
            ground.Begin(input.eye,settings.distance);
            active=true;
        } else {
            bool draw=active;
            ResetScope();
            return draw;
        }
        slot=code+1;
        return false;
    }
    int Budget() const { return settings.density==1 ? 12000 : settings.density==2 ? 30000 : 60000; }

    template<class Emit> int Draw(const Camera& camera, float interpolation, Emit emit) const {
        if (!trail.count) return 0;
        float f=settings.paused ? 1.f : Sat(interpolation);
        const Sample s=trail.Current(f);
        const float t=(float(s.tick)+f)*.05f;
        const float radius=float(settings.distance);
        const int tier=settings.density;
        const int clumps=tier==1 ? 44 : tier==2 ? 90 : 128;
        const int blades=tier==1 ? 4 : tier==2 ? 6 : 7;
        const int cap=Budget();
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
        ground.Visit([&](int ix,int iz,int head) {
            V cell{ix+.5f-s.eye.x,0,iz+.5f-s.eye.z};
            float range=std::sqrt(Sq(cell));
            if (range>radius+1 || !ground.Visible(head,cell,s.eye,camera)) return true;
            // Keep a continuous density gradient. At distance fewer, wider
            // silhouettes take over from the curved near blades.
            float lod=Smooth((range-1.5f)/falloff);
            float amount=clumps*(.062f/(load*load)+.938f*Square(1-lod));
            uint32_t seed=Hash(uint32_t(ix)*0xa341316cu ^ uint32_t(iz)*0xc8013ea4u ^ 331u);
            bool nearTrail=false;
            for (int j=0;j<trail.count;++j) {
                V q=trail.history[j].player;
                if (Square(q.x-ix-.5f)+Square(q.z-iz-.5f)<1.55f) { nearTrail=true; break; }
            }
            for (int i=0;i<amount;++i) {
                Random rng{Hash(seed+uint32_t(i))|1u};
                // Jittered low-discrepancy prefixes keep thin distant cover
                // distributed across the whole tile as its population changes.
                float ux=(seed&1023)*(1.f/1024)+i*.75487767f+.07f*rng();
                float uz=((seed>>10)&1023)*(1.f/1024)+i*.56984029f+.07f*rng();
                float x=ix+(ux-std::floor(ux)), z=iz+(uz-std::floor(uz));
                auto plane=ground.At(head,x,z);
                if (!plane) continue;
                V p{x,plane->Y(x,z),z};
                V e=p-s.eye;
                float d=Dot(e,camera.forward);
                if (d<-.35f || std::abs(Dot(e,camera.right))>d*camera.tanX+.52f ||
                    std::abs(Dot(e,camera.up))>d*camera.tanY+.6f) continue;
                float distance=std::sqrt(Sq(e));
                float fade=Smooth((radius-distance)*4/radius)*Smooth(amount-i);
                if (fade<=0) continue;
                V force=nearTrail ? trail.Bend(p,s,f) : V{};
                float press=force.y;
                float px=x-s.player.x,pz=z-s.player.z;
                float k=Sat((px*.78f-pz*.33f)/.71f);
                float shadow=.38f*Smooth(1-13.5f*(Square(px-.78f*k)+Square(pz+.33f*k)))+
                             .22f*Smooth(1-8*(px*px+pz*pz));
                // The preview's traveling fronts, smaller ripples, and clump
                // variation share world coordinates across tiles and cameras.
                float y=-z;
                float patch=.44f*std::sin(x*1.44f+std::sin(y*1.61f))+.32f*std::cos(y*2.42f-x*.67f)+
                            .24f*std::sin(x*3.2f+y*3.6f);
                float a=x*1.45f+y*.52f-4.6f*t+.55f*std::sin(y*2.1f+x*.64f-t*1.3f)+
                        .32f*std::sin(y*4.8f-t*2);
                float gust=Square(.5f+.5f*std::sin(a))*(.77f+.23f*std::sin(t*2+y+x*.6f));
                float flutter=std::sin(x*6.6f+y*5.4f-t*9.2f);
                V wind{force.x+.12f+.94f*gust+.105f*flutter+.10f*std::sin(x*2.3f+y*1.7f-5*t),0,
                       force.z-.23f*gust-.145f*std::cos(a+y*2.1f)-.08f*std::sin(x*9-y*7-t*6)};
                float height=(.21f+.065f*patch+.08f*(rng()-.5f))*(winter?.73f:1.f);
                bool flower=rng()<(.009f*133/clumps) && !winter;
                float angle=6.283185f*rng();
                float dx=std::cos(angle), dz=std::sin(angle);
                float shade=settings.light*(1-.22f*press)*(1-shadow);
                float widthScale=(tier==1?1.47f:tier==2?1.05f:.89f)*(1+lod*1.59f)*fade;
                for (int j=0;j<blades;++j) {
                    bool bloom=flower && j<2 && distance<9;
                    bool curve=distance<curveLimit;
                    int cost=(curve?3:1)+(bloom?5:0);
                    if (triangles+cost>cap) return false;
                    triangles+=cost;
                    V dir{dx,0,dz};
                    // Golden angle, without trigonometry in the blade loop.
                    float old=dx;
                    dx=-.737394f*dx-.675463f*dz;
                    dz=.675463f*old-.737394f*dz;
                    V base=p+dir*(rng()*(bloom?.104f:.052f));
                    base.y=plane->Y(base.x,base.z)-.01f;
                    float heightFactor=.64f+.64f*rng();
                    float h=height*(bloom?1.42f:heightFactor);
                    V bend=wind+dir*(.14f+.44f*rng());
                    float vertical=1/std::sqrt(1+.74f*Sq(bend));
                    V shift=bend*(h*.96f*vertical);
                    V top=base+shift+up*(h*vertical);
                    float width=(.007f+.006f*rng())*widthScale;
                    if (bloom) width=.0025f*widthScale;
                    float rotation=Dot(shift,camera.right)*4.5f*Sat(.45f-camera.forward.y);
                    V edge=(camera.right-camera.up*rotation)*(width/std::sqrt(1+rotation*rotation));
                    float hue=Sat(.49f+.26f*patch+.53f*(rng()-.5f)+.19f*gust);
                    V c=Mix(low,high,hue)*(shade*(.9f-.15f*dir.z+.32f*gust+.05f*flutter));
                    Vertex tip{top,c*1.18f+V{.092f,.089f,.043f}*settings.light};
                    Vertex left{base-edge,root}, right{base+edge,root};
                    if (curve) {
                        float detail=Smooth((curveLimit-distance)*1.5f);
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
                    if (bloom) {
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
        return triangles;
    }
};
} // namespace Fast::FieldGrass
