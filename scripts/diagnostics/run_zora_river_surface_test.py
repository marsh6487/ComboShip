"""Compile the actual River draw function with a recording native host.

This checks marker scopes, not display-list geometry or game rendering.
"""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ACTOR = ROOT / "soh/src/overlays/actors/ovl_Bg_Spot03_Taki/z_bg_spot03_taki.c"
STUB = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef int32_t s32;
typedef uint32_t u32;
typedef struct { unsigned op,arg,flags,tick; } Gfx;
typedef struct { int projectedPos; } Actor;
typedef struct { Actor actor; } DynaPolyActor;
enum { WATERFALL_CLOSED, WATERFALL_OPENING_IDLE, WATERFALL_OPENING_ANIMATED,
       WATERFALL_OPENED, WATERFALL_CLOSING };
typedef struct { DynaPolyActor dyna; int state; float openingAlpha; int bufferIndex; } BgSpot03Taki;
typedef struct { struct { Gfx* p; } polyXlu; } GraphicsContext;
typedef struct {
    struct { GraphicsContext* gfxCtx; } state;
    struct { struct { int ambientColor[3], light1Color[3]; } lightSettings; } envCtx;
    struct { int state,debugState; } pauseCtx;
    u32 gameplayFrames;
} PlayState;
enum { matrix=1, segment, vertex, display, marker };
enum { object_spot03_object_DL_000B20=10,object_spot03_object_DL_000BC0,
       object_spot03_object_DL_001580,object_spot03_object_Vtx_000800,
       object_spot03_object_Vtx_000990 };
static int enabled,frozen,lookups,mainImpacts,sideImpacts;
static float mainStrength;
enum { GAMEMODE_NORMAL };
static struct { int gameMode; } gSaveContext;
typedef struct { int unused; } Vtx;
typedef struct { int side; } ZoraCascadeBounds;
typedef struct { int side; } ZoraCascadeImpact;
static Vtx nativeVerts[25];
static Vtx* ResourceMgr_LoadVtxByName(char* path) { return nativeVerts; }
static int ZoraCascade_Bounds(const Vtx* v, unsigned n, ZoraCascadeBounds* b) {
    assert(v==nativeVerts && n==25); b->side=0; return 1;
}
static int ResourceMgr_GetZoraRiverStreamBounds(ZoraCascadeBounds* b) { b->side=1; return 1; }
static ZoraCascadeImpact ZoraCascade_Impact(const ZoraCascadeBounds* b) { return (ZoraCascadeImpact){b->side}; }
static void ZoraCascade_DrawImpact(PlayState* play,const ZoraCascadeImpact* i,float strength,unsigned seed) {
    if (i->side) { assert(seed==77 && strength==1.f); ++sideImpacts; }
    else { assert(seed==21 && strength>0.f && strength<=1.f); ++mainImpacts; mainStrength=strength; }
}
int CVarGetInteger(const char* name,int fallback) {
    assert(!strcmp(name,"gEnhancements.Graphics.DynamicWaterfalls"));
    ++lookups;
    return enabled;
}
static int SeasonScene_IsWaterScrollFrozen(PlayState* play) { return frozen; }
#define OPEN_DISPS(ctx) ((void)0)
#define CLOSE_DISPS(ctx) ((void)0)
#define POLY_XLU_DISP play->state.gfxCtx->polyXlu.p
#define gSPMatrix(p,m,f) (*(p)=(Gfx){matrix})
#define gSPSegment(p,seg,addr) (*(p)=(Gfx){segment})
#define gSPVertex(p,v,n,f) (*(p)=(Gfx){vertex,v})
#define gSPDisplayList(p,dl) (*(p)=(Gfx){display,dl})
#define gSPFieldGrass(p,field,fl,t) (*(p)=(Gfx){marker,field,fl,t})
#define Gfx_SetupDL_25Xlu(ctx) ((void)0)
#define Audio_PlaySoundWaterfall(pos,volume) ((void)0)
#include "FieldSurfaceHost.h"
'''
MAIN = r'''
int main(void) {
    unsigned cases=0;
    for(int on=0;on<=1;++on) for(int ice=0;ice<=1;++ice)
    for(int state=0;state<=4;++state) for(int buffer=0;buffer<=1;++buffer)
    for(int paused=0;paused<=1;++paused) {
        enabled=on; frozen=ice; lookups=mainImpacts=sideImpacts=0; mainStrength=0.f;
        Gfx commands[32]={0}; GraphicsContext gfx={{commands}};
        PlayState play={0}; play.state.gfxCtx=&gfx; play.gameplayFrames=137;
        play.envCtx.lightSettings.ambientColor[1]=80;
        play.envCtx.lightSettings.light1Color[1]=100; play.pauseCtx.state=paused;
        BgSpot03Taki actor={0}; actor.state=state; actor.bufferIndex=buffer;
        actor.openingAlpha=state==WATERFALL_CLOSED || state==WATERFALL_OPENING_IDLE ? 255.f :
                           state==WATERFALL_OPENED ? 0.f : 90.f;
        BgSpot03Taki_Draw((Actor*)&actor,&play);
        int policy=0,active=0,gate=0,stream=0,nativeLists=0,verts=0;
        for(Gfx* p=commands;p<gfx.polyXlu.p;++p) {
            if(p->op==marker) {
                if(p->arg==7) {
                    assert(!active && on && !ice);
                    assert(p->flags==(180u|FIELD_SURFACE_ACTOR|FIELD_SURFACE_FALL|FIELD_SURFACE_ONLY|(paused?1024u:0u)));
                    assert(p->tick==137);active=1;
                } else if(p->arg==FIELD_SURFACE_POLICY) {
                    assert(active && !policy); policy=p->flags;
                } else { assert(p->arg==8 && active && policy);active=policy=0; }
            }
            if(p->op==display) {
                ++nativeLists;
                if(active) assert(policy==(p->arg==object_spot03_object_DL_001580 ? FIELD_RIVER_STREAM : FIELD_RIVER_CURTAIN));
                if(p->arg==object_spot03_object_DL_000B20 || p->arg==object_spot03_object_DL_000BC0) gate+=active;
                else {assert(p->arg==object_spot03_object_DL_001580);stream+=active;}
            }
            if(p->op==vertex) { ++verts; assert(p->arg==(buffer ? object_spot03_object_Vtx_000990:object_spot03_object_Vtx_000800)); }
        }
        assert(!active && nativeLists==3 && verts==1 && actor.bufferIndex==!buffer);
        assert(gate==(on && !ice && actor.openingAlpha>=255.f ? 2:0));
        assert(stream==(on && !ice ? 1:0));
        assert(mainImpacts==(on && !ice && actor.openingAlpha>0.f ? 1:0));
        assert(sideImpacts==(on && !ice ? 1:0));
        if(mainImpacts) assert(mainStrength==actor.openingAlpha/255.f);
        ++cases;
    }
    printf("PASS Zora River actual draw packets: %u checkbox/season/opening/buffer/pause combinations; no scope leak\n",cases);
}
'''


RESOURCE_STUB = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
typedef union { struct { int32_t ob[3]; int16_t tc[2]; uint8_t cn[4]; } v; uint64_t align; } Vtx;
#include "mods/zora_cascade_bounds.h"
enum { G_ENDDL=0xdf, G_MTX=0xda, G_DL_OTR_HASH=0x31, G_DL_OTR_FILEPATH=0x27,
       G_BRANCH_Z_OTR=0x35, G_MTX_OTR=0x36, G_MTX_OTR_FILEPATH=0x29,
       G_SETTIMG_OTR_HASH=0x20, G_MOVEMEM_OTR=0x42, G_VTX_OTR_HASH=0x32, G_VTX_OTR_FILEPATH=0x24 };
struct Cmd { struct { uintptr_t w0,w1; } words; };
namespace Ship {
struct IResource { virtual ~IResource()=default; virtual size_t GetPointerSize() {return 0;}
    virtual void* GetRawPointer(){return nullptr;} };
}
namespace Fast {
struct DisplayList : Ship::IResource { std::vector<Cmd> Instructions; };
struct IVertexSource { virtual ~IVertexSource()=default; virtual unsigned GetVertexRecordSize()=0; };
struct Vertex : Ship::IResource, IVertexSource {
    unsigned stride=16; std::vector<Vtx> v;
    unsigned GetVertexRecordSize() override {return stride;}
    size_t GetPointerSize() override {return v.size()*sizeof(Vtx);}
    void* GetRawPointer() override {return v.data();}
};
}
static auto list=std::make_shared<Fast::DisplayList>();
static auto vertices=std::make_shared<Fast::Vertex>();
static std::shared_ptr<Ship::IResource> hashResult=vertices, pathResult=vertices;
struct Owner { std::shared_ptr<Ship::IResource> LoadResource(uint64_t hash) {
    assert(hash==0x12345678abcdef01ULL); return hashResult; } };
static auto testOwner=std::make_shared<Owner>();
#define COMBO_OWN_RM() testOwner
static std::shared_ptr<Ship::IResource> ResourceMgr_GetResourceByNameHandlingMQ(const char* p){
    if (strstr(p,"DL_001580")) return list;
    assert(!strcmp(p,"vertex")); return pathResult;
}
static Cmd command(unsigned op, uintptr_t data, uintptr_t w1=0) {return {{(uintptr_t(op)<<24)|data,w1}};}
'''
RESOURCE_MAIN = r'''
int main(){
    Vtx a{},b{},c{},d{}; a.v.ob[0]=-20; b.v.ob[0]=20; c.v.ob[0]=-10; d.v.ob[0]=10;
    a.v.ob[1]=b.v.ob[1]=0; c.v.ob[1]=d.v.ob[1]=100;
    vertices->v={a,b,c,d};
    ZoraCascadeBounds bounds{};
    const Cmd end=command(G_ENDDL,0);
    const Cmd hash={{0x12345678,0xabcdef01}};
    const Cmd vertex=command(G_VTX_OTR_HASH,(4u<<12)|(4u<<1));
    list->Instructions={vertex,hash,end};
    assert(ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    assert(bounds.lowMin[0]==-20 && bounds.highMax[0]==10 && bounds.max[1]==100);
    vertices->stride=22; assert(ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    list->Instructions={command(G_VTX_OTR_HASH,(3u<<12)|(3u<<1),22),hash,end};
    assert(ResourceMgr_GetZoraRiverStreamBounds(&bounds) && bounds.lowMin[0]==20);
    list->Instructions={command(G_VTX_OTR_FILEPATH,0,(uintptr_t)"vertex"),{{4,0}},end};
    assert(ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    list->Instructions={command(G_VTX_OTR_FILEPATH,0,(uintptr_t)"vertex"),{{4,33u<<16}},end};
    assert(!ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    list->Instructions={command(G_VTX_OTR_HASH,(4u<<12)|(3u<<1)),hash,end};
    assert(!ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    list->Instructions={vertex,hash}; assert(!ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    list->Instructions={vertex}; assert(!ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    list->Instructions={vertex,hash,command(G_MTX,0),end}; assert(!ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    list->Instructions={vertex,hash,end}; vertices->stride=21; assert(!ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    vertices->stride=16; hashResult=std::make_shared<Ship::IResource>(); assert(!ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    hashResult=vertices; list->Instructions={command(G_VTX_OTR_HASH,(4u<<12)|(4u<<1),16),hash,end};
    assert(!ResourceMgr_GetZoraRiverStreamBounds(&bounds));
    puts("PASS actual River resource resolver: hash/path packets, two archive strides, contact bands, malformed and missing data");
}
'''


# Exercise the actual room and high-water dispatch even when all enhancements are off.
SCENE_STUB = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "fast/FieldSurfaceMaterial.h"
typedef uint32_t u32;
typedef int32_t s32;
typedef struct { unsigned field, flags; } Gfx;
typedef struct { struct { Gfx* p; } polyXlu; } GraphicsContext;
typedef struct { int ambientColor[3], light1Color[3]; } EnvLightSettings;
typedef struct { int room,ySurface,xLength,zLength,xMin,zMin; } WaterBox;
typedef struct { WaterBox* waterBoxes; int numWaterBoxes; } CollisionHeader;
typedef struct {
    struct { GraphicsContext* gfxCtx; } state;
    struct { EnvLightSettings lightSettings; } envCtx;
    struct { int state,debugState; } pauseCtx;
    struct { CollisionHeader* colHeader; } colCtx;
    u32 gameplayFrames;
    int sceneNum;
} PlayState;
enum { GAMEMODE_NORMAL, SCENE_LAKE_HYLIA, SCENE_ZORAS_DOMAIN, SCENE_KOKIRI_FOREST,
       SCENE_GERUDO_VALLEY, SCENE_LOST_WOODS, SCENE_HYRULE_FIELD, SCENE_ZORAS_RIVER, SCENE_BOTTOM_OF_THE_WELL };
static struct { int gameMode; } gSaveContext;
static int falls, water, frozen, dry, ice;
static int SeasonScene_IsWaterScrollFrozen(PlayState* p) { return frozen; }
static int SeasonScene_DriesRoomPools(PlayState* p) { return dry; }
static int Seasons_WalksOnWater(void) { return frozen; }
#define CVAR_ENHANCEMENT(x) x
static int CVarGetInteger(const char* name, int fallback) {
    if(!strcmp(name,FIELD_SURFACE_FALL_CVAR)) return falls;
    if(!strcmp(name,FIELD_SURFACE_ICE_CVAR)) return ice;
    if(!strcmp(name,"FieldWater.Enabled")) return water;
    return fallback;
}
#define PHYSICAL_TO_VIRTUAL(addr) NULL
#define gSPFieldGrass(p,f,b,t) (*(p)=(Gfx){f,b})
#define gSPDisplayList(p,d) (*(p)=(Gfx){90,0})
#define Gfx_DrawDListXlu(play,d) gSPDisplayList(play->state.gfxCtx->polyXlu.p++,d)
'''
SCENE_MAIN = r'''
int main(void) {
    Gfx packets[16];
    GraphicsContext gfx={0};
    PlayState p={0};
    p.state.gfxCtx=&gfx;
    for (int bits=0; bits<32; ++bits) {
        falls=bits&1; water=(bits>>1)&1; frozen=(bits>>2)&1; dry=(bits>>3)&1; ice=bits>>4;
        unsigned liquid=frozen?ice:water;
        unsigned expected=(!falls?FIELD_HIDE_LAKE_FALLS:!frozen?FIELD_ROOM_FALL:0) |
                          (liquid?FIELD_ROOM_WATER:0);
        p.sceneNum=SCENE_LAKE_HYLIA;
        Gfx* cursor=packets;
        int room=SceneWater_BeginRoom(&p,&cursor,0);
        assert(room==!!(expected||dry));
        if(room) {
            assert(cursor==packets+2 && packets[0].field==7 && !(packets[0].flags&FIELD_SURFACE_ACTOR));
            assert(packets[1].field==FIELD_SURFACE_POLICY && packets[1].flags==(expected|(dry?FIELD_ROOM_DRY:0)));
        }
        gfx.polyXlu.p=packets;
        SceneWater_DrawSurface(&p,NULL,false);
        if(expected) {
            assert(gfx.polyXlu.p==packets+4 && (packets[0].flags&FIELD_SURFACE_ACTOR));
            assert(packets[1].field==FIELD_SURFACE_POLICY && packets[1].flags==expected);
            assert(packets[2].field==90 && packets[3].field==8);
        } else assert(gfx.polyXlu.p==packets+1 && packets[0].field==90);
        for (int scene=SCENE_ZORAS_DOMAIN;scene<=SCENE_GERUDO_VALLEY;scene++) {
            p.sceneNum=scene;
            cursor=packets;
            int other=SceneWater_BeginRoom(&p,&cursor,0);
            assert(other==!!(dry||liquid||(falls&&!frozen)));
            if(other) {
                assert(cursor[-1].field==FIELD_SURFACE_POLICY);
                assert(!(cursor[-1].flags&FIELD_HIDE_LAKE_FALLS));
                assert(!!(cursor[-1].flags&FIELD_ROOM_FALL)==(falls&&!frozen));
            }
        }
    }
    puts("PASS native Lake room and actor toggle, dry/ice/water matrix and isolation in three other scenes");
}
'''

def main():
    src = ACTOR.read_text()
    draw = src[src.index("void BgSpot03Taki_Draw(Actor* thisx, PlayState* play) {"):]
    assert draw.rstrip().endswith("}")
    with tempfile.TemporaryDirectory() as directory:
        tmp=Path(directory)
        bridge=tmp/"libultraship/bridge/consolevariablebridge.h"
        bridge.parent.mkdir(parents=True)
        bridge.write_text("int CVarGetInteger(const char*,int);\n")
        source=tmp/"test.c"
        source.write_text(STUB+draw+MAIN)
        executable=tmp/"river"
        subprocess.run([os.environ.get("CC","cc"),"-std=c17","-I"+str(tmp),
                        "-I"+str(ROOT/"combo/render"),
                        "-I"+str(ROOT/"libultraship/include"),str(source),"-o",str(executable)],check=True)
        subprocess.run([str(executable)],check=True)
        host = (ROOT / "soh/src/code/z_play.c").read_text()
        start = host.index("static bool SceneWater_IceEnabled(PlayState* play) {")
        end = host.index("static bool CavernSheet_Begin(", start)
        room = host.index("static bool SceneWater_BeginRoom(", end)
        stop = host.index("void Play_Draw(PlayState* play) {", room)
        source.write_text(SCENE_STUB + host[start:end] + host[room:stop] + SCENE_MAIN)
        subprocess.run([os.environ.get("CC","cc"),"-std=c17","-I"+str(ROOT/"libultraship/include"),
                        str(source),"-o",str(executable)],check=True)
        subprocess.run([str(executable)],check=True)
        helpers = (ROOT / "soh/soh/ResourceManagerHelpers.cpp").read_text()
        start = helpers.index('extern "C" int ResourceMgr_GetZoraRiverStreamBounds(')
        end = helpers.index('\nextern "C" Gfx* ResourceMgr_LoadGfxByName(', start)
        source = tmp / "resource.cpp"
        source.write_text(RESOURCE_STUB + helpers[start:end] + RESOURCE_MAIN)
        executable = tmp / "resource"
        subprocess.run([os.environ.get("CXX","c++"),"-std=c++20","-O1","-g",
                        "-fsanitize=address,undefined","-fno-sanitize-recover=all","-fno-pie","-no-pie",
                        "-I"+str(ROOT/"soh"),str(source),"-o",str(executable)],check=True)
        subprocess.run([str(executable)],check=True,
                       env={**os.environ, "ASAN_OPTIONS":"detect_leaks=0"})



if __name__ == "__main__":
    main()
