#include "combo/render/FieldWetContactHost.h"
#include "fast/FieldWaterShader.h"
#include "fast/FieldWetness.h"
#include <cassert>
#include <iostream>

static float TextureB(const std::vector<uint8_t>& tex, float x, float y) {
    float u = (x - std::floor(x)) * 256.f - .5f, v = (y - std::floor(y)) * 256.f - .5f;
    int i = int(std::floor(u)), j = int(std::floor(v));
    u -= i;
    v -= j;
    auto sample = [&](int tx,int ty) {
        return float(tex[((ty&255)*256+(tx&255))*4+2])/255.f;
    };
    return ((1-u)*sample(i,j)+u*sample(i+1,j))*(1-v)+((1-u)*sample(i,j+1)+u*sample(i+1,j+1))*v;
}

int main() {
    const auto wave = Fast::FieldWater::Waves();
    int hits = 0, misses = 0;
    float hitX = 0, hitZ = 0;
    for (int j=-31;j<=31;++j) {
        for (int i=-31;i<=31;++i) {
            float x = i*.10321f, z = j*.12683f;
            const float depression = TextureB(wave,x*.024f,z*.024f)*.72f+
                  TextureB(wave,(.8f*x-.6f*z)*.051f,(.6f*x+.8f*z)*.051f)*.28f;
            assert(std::abs(FieldWetContact_Wave(x*.024f,z*.024f)-TextureB(wave,x*.024f,z*.024f)) < 1e-5f);
            bool hit = FieldWetContact_Puddle(x*60,-z*60,255,0);
            assert(hit == (depression > .42f));
            assert(!FieldWetContact_Puddle(x*60,-z*60,0,0));
            if (hit) { ++hits; hitX = x*60; hitZ = -z*60; }
            else ++misses;
        }
    }
    assert(hits>100 && misses>100);
    FieldWetContactState state{};
    int owner=1;
    FieldWetContact_Scope(&state,&owner,1,2);
    assert(FieldWetContact_Record(&state,10,10,hitX,hitZ,255,0));
    assert(!FieldWetContact_Record(&state,10,10,hitX,hitZ,255,0));
    assert(FieldWetContact_Record(&state,11,11,hitX,hitZ,255,0));
    assert(FieldWetContact_Age(&state.impact[0],11)==1 && FieldWetContact_Age(&state.impact[1],11)==0);
    assert(FieldWetContact_Age(&state.impact[0],24)==14);
    FieldWetContact_Scope(&state,&owner,1,3);
    assert(!state.frameValid && !state.impact[0].active && !state.impact[1].active);

    using namespace Fast::FieldWetness;
    assert(Material("@oot:alt/scenes/shared/spot07_scene/spot07_room_0Tex_004748",5)==7);
    assert(Material("@mm:scenes/nonmq/Z2_33ZORACITY/Z2_33ZORACITYTex_000000",6)==7);
    assert(!Material("@mm:scenes/shared/spot07_scene/spot07_room_0Tex_004748",5));
    assert(!Material("scenes/shared/spot07_scene/caustic_tex",5));
    assert(!Material("objects/object_link_child/boots",5));
    Capture capture;
    Fast::FieldWater::Batch lake;
    capture.Begin((153u << 8) | 200u, 22);
    capture.End();
    capture.ResetScope();
    for (unsigned flags : {205u, 2048u | 205u, 512u | 205u}) {
        lake.Begin(flags, 22, 0);
        lake.Cove();
        capture.CopyRain(lake);
        assert(std::abs(lake.params.wetness[1] - .6f) < 1e-6f);
        assert(lake.params.wetness[0] == 0 && lake.params.wetness[2] == 1);
    }
    lake.Begin(FIELD_SURFACE_ICE | 205u, 22, 0);
    capture.CopyRain(lake);
    assert(lake.params.wetness[1] == 0);
    capture.Reset();
    lake.Begin(205, 23, 0);
    capture.CopyRain(lake);
    assert(lake.params.wetness[1] == 0);
    capture.Begin(255,0);
    capture.Floor(5,0);
    struct V {float wx,wy,wz,x=0,y=0,z=0,w=1;};
    V a{0,0,0}, b{60,0,0}, c{0,0,60}, wall{0,60,0}, topA{0,400,0},topB{60,400,0},topC{0,400,60};
    assert(capture.Eligible(a,b,c,7) && capture.Eligible(a,b,wall,7));
    assert(!capture.Eligible(topA,topB,topC,7) && !capture.Eligible(a,b,a,7));
    capture.hasCamera=true;
    capture.batch.params.eyeTime[2]=2;
    capture.Add(a,b,c,7,false,false);
    capture.Add(a,b,wall,7,false,false);
    assert(capture.batch.vertices.size()==6 && capture.batch.vertices[0].material==2.f &&
          capture.batch.vertices[3].material==7.f);
    capture.Contact(2,(uint32_t(uint16_t(-60))<<16)|uint16_t(120));
    capture.Contact(256|3,(uint32_t(uint16_t(240))<<16)|uint16_t(-120));
    assert(capture.batch.params.wetness[2]==-1.f && capture.batch.params.wetness[3]==-2.f);
    assert(std::abs(capture.batch.params.lightColor[0][3]-1.1f)<1e-5f);
    assert(capture.batch.params.lightColor[1][3]==4.f && capture.batch.params.lightColor[2][3]==2.f);
    assert(std::abs(capture.batch.params.lightColor[3][3]-1.15f)<1e-5f);
    capture.End();
    capture.Contact(0,0);
    assert(capture.batch.params.wetness[2]==-1.f);
    capture.Begin(255,0);
    assert(capture.batch.params.lightColor[0][3]==0.f && capture.batch.params.lightColor[3][3]==0.f);
    std::cout << "PASS wet contact: exact generated wave mask, " << hits << " wet/" << misses
              << " dry points, two impacts, scope/expiry, signed packet and wet wall/floor routing\n";
}
