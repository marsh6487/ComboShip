#include "fast/FieldGrass.h"
#include <iostream>
#include <fstream>
#include <string>
using namespace Fast::FieldGrass;
int main(int argc, char** argv) {
    if(argc!=5) return 1;
    int season=std::stoi(argv[1]);
    int tick=std::stoi(argv[2]);
    std::ifstream f(argv[3]);
    std::ofstream o(argv[4],std::ios::binary);
    if(!f||!o) return 2;
    Sample s;Camera c;
    f>>s.eye.x>>s.eye.y>>s.eye.z>>s.player.x>>s.player.y>>s.player.z
      >>c.right.x>>c.right.y>>c.right.z>>c.up.x>>c.up.y>>c.up.z
      >>c.forward.x>>c.forward.y>>c.forward.z>>c.tanX>>c.tanY;
    // The review's camera path is fixed. Feet set at the specified standing
    // point instead of synthesizing a walking trail.
    s.feet[0]=s.player+V{-.11f,0,0};s.feet[1]=s.player+V{.11f,0,.04f};
    s.tick=tick;
    Meadow m;m.settings.season=season;m.settings.density=2;m.settings.distance=14;
    m.settings.distant=0;m.settings.light=1.f;
    m.trail.Push(s);m.BeginGround(s.eye);
    std::string path;V a,b,d;
    int ground=0,submitted=0;
    while(f>>path>>a.x>>a.y>>a.z>>b.x>>b.y>>b.z>>d.x>>d.y>>d.z) {
        if(IsGround(path)) {m.AddGround(a,b,d);++ground;}
        ++submitted;
    }
    auto emit=[&](Vertex a,Vertex b,Vertex c) {
        for(auto v:{a,b,c}) {
            float data[6]={v.p.x,v.p.y,v.p.z,v.color.x,v.color.y,v.color.z};
            o.write(reinterpret_cast<const char*>(data),sizeof(data));
        }
    };
    int count=m.Draw(c,1,emit);
    std::cerr<<"archive ground triangles "<<ground<<" / "<<submitted<<"; emitted cover "<<count<<" / "<<m.Budget()<<"\n";
    return count>m.Budget()||!o ? 3:0;
}
