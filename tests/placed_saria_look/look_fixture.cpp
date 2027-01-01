// Isolated host API fixture: exact shared policy and extracted native callback.
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "combo/actors/PlacedSariaLook.h"
using s32 = int32_t;
using s16 = int16_t;
using u8 = uint8_t;
using Gfx = uint64_t;
struct Vec3f { float x{}, y{}, z{}; };
struct Vec3s { s16 x{}, y{}, z{}; };
struct Actor {
    s16 params = 0x7E33, yawTowardsPlayer{};
    struct { Vec3s rot; } shape;
    struct { Vec3f pos; } focus;
    float xzDistToPlayer = 70, playerHeightRel = 0;
};
struct Player { Actor actor; };
struct PlayState { Player* player; };
#define GET_PLAYER(play) ((play)->player)
static bool IsSeated(const Actor* actor) { return ((actor->params >> 4) & 15) == 3; }
struct State {
    PlacedSariaLook::Angles look{};
    struct { bool custom{}; const char* poseLimbs[17]{}; const char* heads[3]{}; } resources;
};
static s16 Math_Vec3f_Pitch(Vec3f* from, Vec3f* to) {
    const double dx=to->x-from->x, dz=to->z-from->z, dy=to->y-from->y;
    return static_cast<s16>(std::atan2(dy,std::hypot(dx,dz))*32768.0/3.14159265358979323846);
}
enum { MTXMODE_APPLY=1 };
struct Op { int type; float x,y,z; };
static std::vector<Op> matrixOps;
static void Matrix_Translate(float x,float y,float z,int m){assert(m==MTXMODE_APPLY);matrixOps.push_back({0,x,y,z});}
static void Matrix_RotateXS(s16 angle,int m){assert(m==MTXMODE_APPLY);matrixOps.push_back({1,float(angle),0,0});}
static void Matrix_RotateZS(s16 angle,int m){assert(m==MTXMODE_APPLY);matrixOps.push_back({2,float(angle),0,0});}
/* EXTRACT_NATIVE_CALLBACK */
int main(){
    using namespace PlacedSariaLook;
    assert(RelativeYaw(-32760,32760)==16 && RelativeYaw(32760,-32760)==-16);
    assert(Notices(180,100,0x6AAA));assert(!Notices(180.1f,0,0));assert(!Notices(50,101,0));
    assert(!Notices(50,0,-32768));assert(!Notices(NAN,0,0));
    assert(Target(0x5000,-0x5000).yaw==kMaxYaw && Target(0x5000,-0x5000).pitch==-kMaxPitch);
    for(int a=-kMaxYaw;a<=kMaxYaw;a+=173) for(int b=-kMaxYaw;b<=kMaxYaw;b+=191){
        int v=a;for(int t=0;t<200&&v!=b;++t){
            int n=Approach(static_cast<int16_t>(v), static_cast<int16_t>(b));
            assert(std::abs(n-v)<=kMaxStep && std::abs(n-b)<std::abs(v-b));
            v=n;
        }
        assert(v==b);
    }
    Actor actor;Player player;PlayState play{&player};State state;
    actor.focus.pos={0,20,0};player.actor.focus.pos={40,42,0};actor.yawTowardsPlayer=0x4000;
    for(int t=0;t<100;++t)UpdateLook(state,&actor,&play,true);
    assert(state.look.yaw==kMaxYaw && state.look.pitch>0);
    assert(actor.shape.rot.y==0 && actor.focus.pos.y==20);
    const char head[]="head", limb[]="limb";
    state.resources.heads[2]=head;state.resources.poseLimbs[16]=limb;state.resources.poseLimbs[3]=limb;
    DrawContext context{&actor,state,2,true};
    const Vec3f fitted{23,24,25};Vec3f pos=fitted;Vec3s rot{};
    Gfx* display=nullptr;
    {
        ScopedDrawContext scope(context);
        // Head variant takes priority over pose limb, and rotates around the native neck.
        matrixOps.clear();assert(!Override(&play,16,&display,&pos,&rot,&actor));
        assert(display==reinterpret_cast<Gfx*>(const_cast<char*>(head)));
        assert(matrixOps.size()==4 && matrixOps[0].type==0 && matrixOps[0].x==900);
        assert(matrixOps[1].type==1 && matrixOps[1].x==state.look.yaw);
        assert(matrixOps[2].type==2 && matrixOps[2].x==state.look.pitch && matrixOps[3].x==-900);
        state.resources.custom=true;
        matrixOps.clear();Override(&play,16,&display,&pos,&rot,&actor);
        assert(matrixOps[0].x==23 && matrixOps[0].y==24 && matrixOps[0].z==25 && matrixOps[3].z==-25);
        matrixOps.clear();Override(&play,3,&display,&pos,&rot,&actor);
        assert(display==reinterpret_cast<Gfx*>(const_cast<char*>(limb)) && matrixOps.empty());
        // Nested draw restores the outer pointer; non-gift pose must not rotate.
        Actor other;
        DrawContext nested{&other,state,2,false};
        {ScopedDrawContext inner(nested);Override(&play,16,&display,&pos,&rot,&other);assert(matrixOps.empty());}
        assert(sDrawContext==&context);
        state.look={};Override(&play,16,&display,&pos,&rot,&actor);
        assert(matrixOps.size()==4); // Stable operation topology entering/leaving range.
    }
    assert(sDrawContext==nullptr);
    for(int i=0;i<60;++i)UpdateLook(state,&actor,&play,true);
    actor.xzDistToPlayer=200;
    for(int i=0;i<60;++i)UpdateLook(state,&actor,&play,true);
    assert(state.look.yaw==0 && state.look.pitch==0);
    actor.xzDistToPlayer=70;actor.params=0x7E23; // Ocarina pose is untouched.
    for(int i=0;i<60;++i)UpdateLook(state,&actor,&play,true);
    assert(state.look.yaw==0);
    actor.params=0x7E33;
    for(int i=0;i<60;++i)UpdateLook(state,&actor,&play,false);
    assert(state.look.yaw==0 && state.look.pitch==0);
    std::puts("PASS bounded head tracking, return-to-idle, native/fitted neck, eye/limb priority, unchanged body, scoped draw context and stable operation stream");
}
