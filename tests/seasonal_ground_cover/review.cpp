// Offline review of actual production FieldGrass geometry on an original
// synthetic two-bank terrain. No game resources or room maps are required.
#include "fast/FieldGrass.h"
#include "wetness_review.h"
#include <array>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
using namespace Fast::FieldGrass;

static constexpr int W=920,H=540;
struct Screen {float x,y,z; V color;};
struct Raster {
    Sample sample;
    Camera camera;
    int season;
    float wet=-1.f;
    std::vector<V> pixels=std::vector<V>(W*H);
    std::vector<float> depth=std::vector<float>(W*H,std::numeric_limits<float>::max());
    V fog{.70f,.79f,.82f};
    V GroundColor(float x,float z,float facing) const {
        const bool path=std::abs(x)<.62f;
        const V bases[]={{.30f,.47f,.15f},{.32f,.27f,.16f},{.78f,.84f,.87f},{.29f,.49f,.19f}};
        V base=path ? (season==2?V{.59f,.63f,.64f}:V{.47f,.43f,.32f}):bases[season];
        float noise=.89f+.08f*std::sin(x*12+z*11)*std::cos(z*19-x*7)+
                    .07f*std::sin(x*41+std::sin(z*51))+.08f*std::cos(z*5.4f+x*3.1f);
        if (wet<0.f) return base*noise;
        // Procedural, staggered cobbles only for the wetness material study.
        // The source-game road material is deliberately not approximated here.
        if (path) {
            const float row=std::floor(z*6.7f);
            const float xp=x*5.f+(int(row)&1)*.5f;
            const float ux=xp-std::floor(xp), uz=z*6.7f-row;
            const float edge=std::min({ux,1.f-ux,uz,1.f-uz});
            const float joint=Smooth(edge/.09f);
            const float tone=.85f+.15f*std::sin(std::floor(xp)*23.17f+row*43.71f);
            base=Mix(V{.24f,.25f,.22f},V{.51f,.52f,.49f}*tone,joint);
            const float puddle=Smooth((.50f+.32f*std::sin(x*6.4f+std::sin(z*2.8f))+
                                       .18f*std::cos(z*7.f+x*4.f)-.38f)*2.5f);
            const float detail=Sat(.55f+.22f*std::sin(z*7.f+x*2.f+std::sin(x*4.3f))+
                                   .17f*std::cos(z*14.f-x*8.f+std::sin(z*5.2f))+
                                   .06f*std::sin(x*35.f+z*24.f));
            return WetnessReview::Shade(base*noise,wet,.34f,facing,puddle,detail);
        }
        return WetnessReview::Shade(base*noise,wet,.91f,facing,0.f,0.f);
    }
    V Fog(V color,float z) const {return Mix(color,fog,Smooth((z-8)/22.f)*.73f);}
    void Background() {
        for(int y=0;y<H;++y) for(int x=0;x<W;++x) {
            float u=(2.f*(x+.5f)/W-1.f)*camera.tanX;
            float v=(1.f-2.f*(y+.5f)/H)*camera.tanY;
            V ray=camera.forward+camera.right*u+camera.up*v;
            const int i=y*W+x;
            if(ray.y<-.001f) {
                float t=-sample.eye.y/ray.y; V p=sample.eye+ray*t;
                depth[i]=t; pixels[i]=Fog(GroundColor(p.x,p.z,-ray.y/std::sqrt(Sq(ray))),t);
            } else pixels[i]=Mix(fog,V{.39f,.61f,.75f},Sat(ray.y));
        }
    }
    Screen Project(Vertex v) const {
        V rel=v.p-sample.eye;
        float z=Dot(rel,camera.forward);
        if(z<=.02f) return {0,0,-1,v.color};
        return {(Dot(rel,camera.right)/(z*camera.tanX)+1)*W*.5f,
                (1-Dot(rel,camera.up)/(z*camera.tanY))*H*.5f,z,v.color};
    }
    static float Edge(Screen a,Screen b,float x,float y) {
        return (x-a.x)*(b.y-a.y)-(y-a.y)*(b.x-a.x);
    }
    void Tri(Vertex va,Vertex vb,Vertex vc) {
        const Screen a=Project(va),b=Project(vb),c=Project(vc);
        if(a.z<0||b.z<0||c.z<0) return;
        const float area=Edge(a,b,c.x,c.y);
        if(std::abs(area)<1.e-5f) return;
        int x0=std::max(0,int(std::floor(std::min({a.x,b.x,c.x}))));
        int y0=std::max(0,int(std::floor(std::min({a.y,b.y,c.y}))));
        int x1=std::min(W-1,int(std::ceil(std::max({a.x,b.x,c.x}))));
        int y1=std::min(H-1,int(std::ceil(std::max({a.y,b.y,c.y}))));
        for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
            const float wa=Edge(b,c,x+.5f,y+.5f)/area;
            const float wb=Edge(c,a,x+.5f,y+.5f)/area;
            const float wc=1-wa-wb;
            if(std::min({wa,wb,wc})<0.f) continue;
            const float iz=wa/a.z+wb/b.z+wc/c.z;
            if(iz<=0.f) continue;
            const float z=1.f/iz;
            const int i=y*W+x;
            if(z>=depth[i]) continue;
            depth[i]=z;
            pixels[i]=Fog((a.color*(wa/a.z)+b.color*(wb/b.z)+c.color*(wc/c.z))*z,z);
        }
    }
    void Write(const std::string& file) const {
        std::ofstream out(file,std::ios::binary); out<<"P6\n"<<W<<" "<<H<<"\n255\n";
        for(auto v:pixels) for(auto c:{v.x,v.y,v.z}) out.put(char(std::clamp(int(c*255.f+.5f),0,255)));
        if(!out) throw std::runtime_error("could not write review");
    }
};
int main(int argc,char** argv) {
    WetnessReview::Film wet;
    wet.Step(12.f,1.f);
    if (wet.amount<=.65f || wet.amount>=1.f) return 3;
    const float initialWet=wet.amount;
    wet.Step(10.f,0.f,true);
    if (wet.amount!=initialWet) return 4;
    wet.Step(12.f,0.f);
    if (wet.amount>=initialWet || wet.amount<=0.f) return 5;
    if (wet.amount<=.01f) return 6;
    const V dry{.4f,.45f,.4f};
    const V unchanged=WetnessReview::Shade(dry,0.f,.8f,.5f,1.f,1.f);
    if (Sq(unchanged-dry)>1.e-9f) return 7;
    const std::string prefix=argc>1?argv[1]:"cover";
    const bool hashOnly=prefix=="--hash";
    const unsigned tick=argc>2?unsigned(std::stoul(argv[2])):84;
    for(int season=0;season<4;++season) {
        Meadow meadow; meadow.settings.season=season;
        meadow.settings.density=2; meadow.settings.distance=14; meadow.settings.light=1.f;
        meadow.settings.distant=1;
        Raster r; r.season=season; r.sample.tick=tick;
        r.sample.eye={0,.95f,0}; r.sample.player={0,0,2.5f};
        r.sample.feet[0]={-.1f,0,2.5f}; r.sample.feet[1]={.1f,0,2.5f};
        r.camera={{1,0,0},{0,.8815f,.4722f},{0,-.4722f,.8815f},.78f,.78f*H/W};
        meadow.trail.Push(r.sample); meadow.BeginGround(r.sample.eye);
        auto rectangle=[&](float left,float right) {
            const V a{left,0,-9},b{right,0,-9},c{right,0,28},d{left,0,28};
            meadow.AddGround(a,b,c); meadow.AddGround(a,c,d);
        };
        rectangle(-22,-.62f); rectangle(.62f,22);
        const bool wetStudy=prefix.ends_with("wet");
        if(wetStudy) {
            WetnessReview::Film film;
            if(season>0) film.Step(9.f*float(season),1.f);
            if(season==3) film.Step(30.f,0.f);
            r.wet=film.amount;
            r.season=0;
            meadow.settings.season=0;
            std::cout<<"film "<<r.wet<<" ";
        }
        if(!hashOnly) r.Background();
        uint64_t hash=1469598103934665603ULL;
        int emitted=0;
        auto emit=[&](Vertex a,Vertex b,Vertex c) {
            for(auto v:{a,b,c}) for(float f:{v.p.x,v.p.y,v.p.z,v.color.x,v.color.y,v.color.z}) {
                uint32_t bits; std::memcpy(&bits,&f,4);
                hash=(hash^bits)*1099511628211ULL;
            }
            ++emitted;
            if(!hashOnly) {
                if(wetStudy) {
                    for(Vertex* v:{&a,&b,&c}) v->color=WetnessReview::Shade(v->color,r.wet,.67f,.45f,0.f,0.f);
                }
                r.Tri(a,b,c);
            }
        };
        const int count=meadow.Draw(r.camera,1,emit);
        if(count!=emitted || count>meadow.Budget()) return 2;
        std::cout<<season<<" "<<count<<" "<<std::hex<<hash<<std::dec<<"\n";
        if(!hashOnly) r.Write(prefix+std::to_string(season)+".ppm");
    }
}
