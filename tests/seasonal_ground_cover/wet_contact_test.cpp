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
    assert(FieldWetContact_Record(&state,10,10,hitX,hitZ,-45.f,255,0));
    assert(!FieldWetContact_Record(&state,10,10,hitX,hitZ,-45.f,255,0));
    assert(FieldWetContact_Record(&state,11,11,hitX,hitZ,-45.f,255,0));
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
    for (auto path : {"@oot:alt/scenes/shared/spot07_scene/s07_yuka_01_2DF80",
                      "scenes/shared/spot07_scene/s07_yuka_02_38780",
                      "scenes/shared/spot07_scene/s07_yuka_03_3DB80",
                      "scenes/shared/spot07_scene/s07_kaidan_01_17A80",
                      "scenes/shared/spot07_scene/s07_kabe_01_80",
                      "scenes/shared/spot07_scene/s07_kmn_01_1A480"}) {
        assert(Material(path,5)==8);
        assert(Material(path,0)!=8 && Material(path,6)!=8);
    }
    for (auto path : {"scenes/shared/spot07_scene/s07_01_92",
                      "scenes/shared/spot07_scene/s07_toki_01_2A080",
                      "scenes/shared/spot07_scene/s07_nuki_01_24C80",
                      "objects/object_spot07_object/object_spot07_object_Tex_004930"})
        assert(!Material(path,5));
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
    assert(capture.batch.vertices.size() == 6 &&
           capture.batch.vertices[0].material == 8.f &&
           capture.batch.vertices[3].material == 9.f);
    // Authored upper/lower walkways, ramp and wall remain damp while the
    // occupied floor height changes. Above-camera ceilings never get puddles.
    V ramp{0,30,60}, remoteA{0,-920,0}, remoteB{60,-920,0}, remoteC{0,-920,60};
    assert(capture.Eligible(topA,topB,topC,8) && capture.Eligible(remoteA,remoteB,remoteC,8));
    assert(capture.Eligible(a,b,ramp,8) && !capture.Eligible(a,a,a,8));
    capture.Add(a,b,c,8,false,false);
    capture.Add(a,b,ramp,8,false,false);
    capture.Add(a,b,wall,8,false,false);
    capture.Add(topA,topB,topC,8,false,false);
    capture.Add(remoteA,remoteB,remoteC,8,false,false);
    assert(capture.batch.vertices.size()==21);
    assert(capture.batch.vertices[6].material==8.f && capture.batch.vertices[9].material==8.f &&
           capture.batch.vertices[12].material==9.f && capture.batch.vertices[15].material==9.f &&
           capture.batch.vertices[18].material==8.f);
    // Looking up a long ramp, both windings are visible even when the
    // centroid is above the camera. The other game retains ordinary stone.
    V high{0, 600, 1200};
    capture.Add(a, b, high, 8, false, false);
    capture.Add(a, high, b, 8, false, false);
    assert(capture.batch.vertices[21].material == 8.f &&
           capture.batch.vertices[24].material == 8.f);
    Capture hall;
    hall.Begin(255, 0);
    hall.Floor(6, 0);
    hall.hasCamera = true;
    hall.batch.params.eyeTime[2] = 2;
    hall.Add(a, b, c, 7, false, false);
    hall.Add(a, b, wall, 7, false, false);
    assert(hall.batch.vertices.size() == 6 &&
           hall.batch.vertices[0].material == 2.f &&
           hall.batch.vertices[3].material == 7.f);
    capture.floor=800.f;
    assert(capture.Eligible(a,b,c,8) && capture.Eligible(remoteA,remoteB,remoteC,8));
    capture.Contact(2,(uint32_t(uint16_t(-60))<<16)|uint16_t(120));
    capture.Contact(256|3,(uint32_t(uint16_t(240))<<16)|uint16_t(-120));
    assert(capture.batch.params.wetness[2]==-1.f && capture.batch.params.wetness[3]==-2.f);
    assert(std::abs(capture.batch.params.lightColor[0][3]-1.1f)<1e-5f);
    assert(capture.batch.params.lightColor[1][3]==4.f && capture.batch.params.lightColor[2][3]==2.f);
    assert(std::abs(capture.batch.params.lightColor[3][3]-1.15f)<1e-5f);
    capture.ContactHeight(0,-45);
    capture.ContactHeight(1,120);
    assert(capture.batch.params.lightColor[0][3]==(-45+32770)*16+3);
    assert(capture.batch.params.lightColor[3][3]==(120+32770)*16+4);
    capture.ContactHeight(1,200);
    assert(capture.batch.params.lightColor[3][3]==(120+32770)*16+4);
    capture.End();
    capture.Contact(0,0);
    assert(capture.batch.params.wetness[2]==-1.f);
    capture.Begin(255,0);
    assert(capture.batch.params.lightColor[0][3]==0.f && capture.batch.params.lightColor[3][3]==0.f);
    // Snapshot rectangles use the actual projected viewport, not the
    // world bounds. D3D's target coordinates reverse framebuffer Y.
    Fast::FieldWater::Batch local;
    local.params.viewport[0]=20;local.params.viewport[1]=10;
    local.params.viewport[2]=100;local.params.viewport[3]=60;
    local.vertices={{{-.5f,-.5f,0,1},{0,0,0},5},
                    {{0.f,-.5f,0,1},{0,0,0},5},
                    {{0.f,0.f,0,1},{0,0,0},5}};
    const auto gl=Fast::FieldWater::LocalSnapshotBounds(local,200,100,false);
    const auto dx=Fast::FieldWater::LocalSnapshotBounds(local,200,100,true);
    assert(gl.x0==43 && gl.x1==72 && gl.y0==23 && gl.y1==42);
    assert(dx.x0==43 && dx.x1==72 && dx.y0==58 && dx.y1==77);
    for (float ice : {4.f, 6.f}) {
      for (auto &v : local.vertices)
        v.material = ice;
      assert(Fast::FieldWater::LocalSnapshotBounds(local, 200, 100, false)
                 .Full(200, 100));
      assert(Fast::FieldWater::LocalSnapshotBounds(local, 200, 100, true)
                 .Full(200, 100));
    }
    for (auto &v : local.vertices)
      v.material = 5.f;
    local.vertices[0].material=0.f;
    assert(Fast::FieldWater::LocalSnapshotBounds(local,200,100,true).Full(200,100));
    local.params.fog[3]=2;local.params.wetness[0]=.2f;
    assert(!Fast::FieldWater::LocalSnapshotBounds(local,200,100,true).Full(200,100));
    local.params.wetness[0]=.8f;
    assert(Fast::FieldWater::LocalSnapshotBounds(local,200,100,true).Full(200,100));
    local.vertices[0].material=5;local.vertices[1].clip[3]=0;
    assert(Fast::FieldWater::LocalSnapshotBounds(local,200,100,true).Full(200,100));
    std::cout << "PASS local snapshot bounds, off-axis viewport, D3D Y, SSR and near-plane fallback\n";
    std::cout << "PASS wet contact: exact generated wave mask, " << hits << " wet/" << misses
              << " dry points, two impacts, scope/expiry, signed packet and wet wall/floor routing\n";
}
