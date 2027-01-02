// Focused native-independent regression for receiver continuity and the winter/cavern switch.
// c++ -std=c++20 -Ilibultraship/include tests/seasonal_ground_cover/fog_near_capture_test.cpp -o fog_test && ./fog_test
#include "fast/FieldFog.h"
#include <cassert>
#include <iostream>

using namespace Fast::FieldFog;

struct Vertex { float wx, wy, wz; };
struct View { int x, y, width, height; };
struct FogColor { int r, g, b; };

static void Start(Capture& capture, unsigned tick, unsigned mode, int x = 0) {
    capture.FrameReset();
    capture.Begin(255, tick);
    capture.Player(uint16_t(x), 0);
    capture.Context(mode, 1);
}

static float MaxWake(const Capture& c) {
    float wake=0.f;
    for (const auto& cell:c.batch.fogGrid) wake=std::max(wake,cell[3]);
    return wake;
}


// Project using the actual native column convention, including aspect and
// D3D depth packing, then undo with the exact constants consumed by HLSL.
static void CheckDXReconstruction() {
    constexpr float sx=1.55f, sy=1.73f, aspect=.81f, A=1.002002f, B=-.2002002f;
    const View view{13,27,1802,1011};
    for(float yaw : {-.71f,.38f}) for(float pitch : {-.48f,.23f}) {
        const float r[3]={std::cos(yaw),-std::sin(yaw),0.f};
        const float u[3]={-std::sin(yaw)*std::sin(pitch),-std::cos(yaw)*std::sin(pitch),std::cos(pitch)};
        const float f[3]={std::sin(yaw)*std::cos(pitch),std::cos(yaw)*std::cos(pitch),std::sin(pitch)};
        const float eye[3]={-7.3f,12.2f,2.7f};
        float p[4][4]{};
        for(int i=0;i<3;++i) {
            const int j=i==0?0:3-i;
            const float sign=i==1?-1.f:1.f;
            p[j][0]=sign*r[i]*sx; p[j][1]=sign*u[i]*sy;
            p[j][2]=sign*f[i]*A; p[j][3]=sign*f[i];
            p[3][0]-=eye[i]*60.f*r[i]*sx; p[3][1]-=eye[i]*60.f*u[i]*sy;
            p[3][2]-=eye[i]*60.f*f[i]*A; p[3][3]-=eye[i]*60.f*f[i];
        }
        p[3][2]+=60.f*B;
        Fast::FieldWater::Batch batch;
        assert(batch.Camera(p,aspect,view,FogColor{50,80,100}));
        auto v=batch.params;
        v.Target(1920.f,1080.f,true);
        for(float d : {.23f,2.5f,18.f,37.f}) for(float ndcX : {-.74f,.48f}) {
            const float ndcY=-.36f;
            float world[3]{};
            for(int i=0;i<3;++i)
                world[i]=eye[i]+d*(f[i]+r[i]*ndcX/(sx*aspect)+u[i]*ndcY/sy);
            const float game[4]={world[0]*60,world[2]*60,-world[1]*60,1.f};
            float clip[4]{};
            for(int i=0;i<4;++i) for(int j=0;j<4;++j) clip[i]+=game[j]*p[j][i];
            const float uvX=(view.x+view.width*.5f*(1.f+aspect*clip[0]/clip[3]))/1920.f;
            const float uvY=1.f-(view.y+view.height*.5f*(1.f+clip[1]/clip[3]))/1080.f;
            const float depth=.5f*(1.f+clip[2]/clip[3]);
            const float nx=(uvX-v.viewport[0])/v.viewport[2];
            const float ny=(uvY-v.viewport[1])/v.viewport[3];
            const float distance=-.5f*v.depthMode[1]/(.5f*(v.depthMode[0]+1.f)-depth);
            for(int i=0;i<3;++i) {
                const float actual=v.eyeTime[i]+distance*(v.forwardLight[i]+v.rightX[i]*nx/v.rightX[3]+v.upY[i]*ny/v.upY[3]);
                assert(std::abs(actual-world[i])<.003f);
            }
        }
    }
    std::cout << "PASS pitched/yawed DX11 hardware depth, offset viewport and exact world inverse projection\n";
}

int main() {
    CheckDXReconstruction();
    Capture c;
    // A diagonal bridge crosses a water box. The rail is 15 units wide
    // and 36 above the deck. Reversing room DL order must not lift mist.
    for (unsigned profile : {0u, 1u, 2u, 3u}) {
      for (bool railFirst : {true, false}) {
        Start(c, 1, profile);
        c.WaterBounds(34, 0, -60);
        c.WaterBounds(35, 600, -300);
        c.WaterBounds(36, 600, -300);
        auto deck = [&] {
          c.Add(Vertex{-300, 0, -300}, Vertex{300, 0, -300},
                Vertex{300, 0, 300});
          c.Add(Vertex{-300, 0, -300}, Vertex{-300, 0, 300},
                Vertex{300, 0, 300});
        };
        auto rail = [&] {
          const Vertex a{-104, 36, 96}, b{96, 36, -104}, d{-94, 36, 106},
              e{106, 36, -94};
          c.Add(a, b, d);
          c.Add(d, b, e);
        };
        if (railFirst) {
          rail();
          assert(c.batch.fogGrid[64 * Size + 64][0] > .5f);
          deck();
        } else {
          deck();
          rail();
        }
        c.Close();
        for (int i = 61; i <= 66; ++i) {
          const auto &cell = c.batch.fogGrid[i * Size + i];
          assert(cell[2] == 1.f && cell[0] == 0.f && cell[1] <= 0.f);
        }
      }
    }
    // An overhead gate canopy overlaps a walkable exit, in either DL order.
    // This is a synthetic receiver regression, not a captured native scene.
    for (unsigned profile : {0u, 1u}) {
      for (bool roofFirst : {false, true}) {
        Start(c, 2, profile);
        auto plane = [&](float y) {
          c.Add(Vertex{-180, y, -180}, Vertex{180, y, -180},
                Vertex{180, y, 180});
          c.Add(Vertex{-180, y, -180}, Vertex{-180, y, 180},
                Vertex{180, y, 180});
        };
        if (roofFirst) {
          plane(240);
          plane(0);
        } else {
          plane(0);
          plane(240);
        }
        assert(c.batch.fogGrid[64 * Size + 64][0] == 0.f);
      }
    }
    std::cout << "PASS portal roof cannot lift overlapping ground fog\n";
    Start(c, 2, 0);
    c.SetCell(64, 64, 0.f, false);
    c.SetCell(64, 64, 3.f, false, true);
    assert(c.batch.fogGrid[64 * Size + 64][0] == 0.f); // narrow prop above occupied floor
    c.player.z = 3.f;
    c.SetCell(64, 64, 3.f, false, true);
    assert(c.batch.fogGrid[64 * Size + 64][0] == 3.f); // occupied upper crossing
    c.player.z = 0.f;
    c.SetCell(62, 62, 0.f, false);
    c.SetCell(64, 62, 0.f, false);
    c.SetCell(63, 62, 1.8f, false, true);
    c.SuppressRaisedPropRidges();
    assert(c.batch.fogGrid[62 * Size + 63][0] == 0.f);
    c.SetCell(63, 63, 0.f, true);
    c.SetCell(63, 63, .6f, false, true);
    assert(c.batch.fogGrid[63 * Size + 63][0] ==
           .6f); // narrow crossing above open water
    std::cout << "PASS diagonal rail over deck, reverse submission, open water "
                 "and separate floors\n";
    Start(c,10,6);
    assert(c.cold && c.cavern && c.game==0u);
    float p[4][4]{};
    p[0][0]=1.3f;
    p[1][1]=1.73f;
    p[2][2]=p[2][3]=-1.f;
    p[3][1]=-104.f;
    p[3][2]=-12.f;
    assert(c.Camera(p,1.f,View{0,0,320,240},FogColor{50,80,100}));
    assert(c.batch.params.fog[3]==5.f);
    Start(c,11,3);
    assert(c.cold && !c.cavern && c.game==1u && c.sampleCount==0);
    assert(c.Camera(p,1.f,View{0,0,320,240},FogColor{50,80,100}));
    assert(c.batch.params.fog[3]==4.f);

    Start(c,12,1);
    assert(!c.cold && !c.cavern && c.game==1u);
    const Vertex a{-600.f,0.f,-600.f}, b{600.f,0.f,-600.f}, d{-600.f,0.f,600.f};
    c.AddNear(a,b,d);
    assert(c.nearTriangles==1 && c.nearCells<=400 && c.triangles==1);
    unsigned filled=0;
    for (const auto& cell:c.batch.fogGrid) filled+=cell[2]>0.f;
    assert(filled>16 && filled<=400);
    c.AddNear(Vertex{900.f,0.f,900.f},Vertex{1200.f,0.f,900.f},Vertex{900.f,0.f,1200.f});
    c.AddNear(Vertex{-120.f,480.f,-120.f},Vertex{120.f,480.f,-120.f},Vertex{-120.f,480.f,120.f});
    assert(c.nearTriangles==1);
    for(unsigned i=0;i<256;++i) c.AddNear(a,b,d);
    assert(c.nearCells<=MaxNearCells && c.nearTriangles<=MaxNearTriangles);
    assert(c.rasterCells<=MaxRasterCells && c.triangles<=MaxTriangles);

    Start(c,13,1);
    c.hasCamera=true;
    c.batch.params.eyeTime[1]=-6.5f;
    c.AddNear(Vertex{-60.f,0.f,360.f},Vertex{60.f,0.f,360.f},Vertex{-60.f,0.f,540.f});
    assert(c.nearTriangles==1); // behind player, within camera coverage
    assert(c.batch.fogGrid[49*Size+63][2]>0.f);
    Start(c,13,1);
    c.SetCell(63,64,0.f,false);
    c.SetCell(65,64,.25f,false);
    c.SetCell(63,67,0.f,false);
    c.SetCell(65,67,1.f,false); // discontinuity, never bridge
    c.SetCell(63,70,0.f,false);
    c.SetCell(65,70,0.f,true);  // shore boundary, never bridge
    c.SetCell(20,20,0.f,false);
    c.SetCell(22,20,0.f,false); // outside the local stitch radius
    c.StitchNearReceiver();
    auto at=[&](unsigned x,unsigned y){return c.batch.fogGrid[y*Size+x];};
    assert(at(64,64)[2]==.68f && std::abs(at(64,64)[0]/at(64,64)[2]-.125f)<.00001f);
    assert(at(64,67)[2]==0.f && at(64,70)[2]==0.f && at(21,20)[2]==0.f);

    Start(c,14,1);
    c.Add(a,b,d);
    c.Close();
    assert(MaxWake(c)>0.f);  // initial contact
    for (unsigned t=15;t<=40;++t) {
        Start(c,t,1);
        c.Add(a,b,d);
        c.Close();
    }
    assert(MaxWake(c)==0.f); // idle cannot keep the ground clear indefinitely
    Start(c,41,1,3);
    c.Add(a,b,d);
    c.Close();
    assert(c.sampleCount==1 && MaxWake(c)>0.f); // walking, not just running
    Start(c,41,1,3);
    c.Add(a,b,d);
    c.Close();
    assert(c.sampleCount==1); // same logic tick, no duplicate wake
    Start(c,42,6,3);
    assert(c.sampleCount==0 && c.cavern);
    std::cout<<"PASS fog near/idle capture: bounded clipped terrain, isolated gap stitching, mode 5 cavern, idle wake fade and logic/scene reset\n";
}
