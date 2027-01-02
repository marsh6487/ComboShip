#!/usr/bin/env python3
"""Compile production native cascade geometry and verify runtime draw packets with bounded stubs."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TEST = r'''
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef int32_t s32;
typedef int16_t s16;
typedef uint8_t u8;
typedef union { struct { s32 ob[3]; unsigned short flag; s16 tc[2]; u8 cn[4]; } v; long long a; } Vtx;
typedef struct { unsigned op, arg, flags, tick; } Gfx;
typedef struct { struct { Gfx* p; } polyXlu; } GraphicsContext;
typedef struct {
    struct { GraphicsContext* gfxCtx; } state;
    struct { struct { int ambientColor[3], light1Color[3]; } lightSettings; } envCtx;
    struct { int state, debugState; } pauseCtx;
    unsigned gameplayFrames;
} PlayState;
enum { GAMEMODE_NORMAL };
static struct { int gameMode; } gSaveContext;
static int enabled, frozen, failAllocation, used, loaded, triangles;
static Vtx arena[4096];
static Gfx commands[4096];
static int CVarGetInteger(const char* c, int fallback) { (void)c; (void)fallback; return enabled; }
static int SeasonScene_IsWaterScrollFrozen(PlayState* play) { (void)play; return frozen; }
static void* Graph_Alloc(GraphicsContext* gfx, size_t size) {
    (void)gfx;
    assert(size % sizeof(Vtx)==0);
    if(failAllocation) return NULL;
    assert(used+size/sizeof(Vtx)<=4096);
    Vtx* ptr=arena+used; used+=size/sizeof(Vtx); return ptr;
}
static void record(Gfx* p, unsigned op) { assert(p>=commands && p<commands+4096); p->op=op; }
static void record_vertex(Gfx* p, uintptr_t ptr, int n, int start) {
    assert(n>0 && start>=0 && start+n<=32);
    assert(ptr >= (uintptr_t)arena && ptr+n*sizeof(Vtx) <= (uintptr_t)(arena+used));
    if(start==0) loaded=n; else { assert(start==loaded); loaded+=n; }
    record(p, 3);
}
static void record_tri(Gfx* p,int a,int b,int c,int d,int e,int f) {
    assert(a>=0&&b>=0&&c>=0&&d>=0&&e>=0&&f>=0);
    assert(a<loaded&&b<loaded&&c<loaded&&d<loaded&&e<loaded&&f<loaded);
    ++triangles; record(p, 4);
}
#define gSPFieldGrass(p,a,f,t) (*(p)=(Gfx){1,a,f,t})
#define gSPVertex(p,v,n,f) record_vertex(p,v,n,f)
#define gSP2Triangles(p,a,b,c,fl,d,e,f,fl2) record_tri(p,a,b,c,d,e,f)
#define Gfx_SetupDL_25Xlu(gfx) ((void)(gfx))
#define gDPPipeSync(p) record(p,2)
#define gSPClearGeometryMode(p,...) record(p,2)
#define gDPSetCycleType(p,...) record(p,2)
#define gDPSetRenderMode(p,...) record(p,2)
#define gDPSetEnvColor(p,...) record(p,2)
enum { TEXEL0=1, SHADE=2, ENVIRONMENT=3 };
#define gDPSetCombineLERP(p,a,b,c,d,A,B,C,D,e,f,g,h,E,F,G,H) do { \
    assert(A==E && B==F && C==G && D==H); \
    assert((A==TEXEL0 && !B && C==SHADE && !D) || (!A && !B && !C && D==SHADE)); \
    record(p,A==TEXEL0?5:6); } while(0)
#define gSPTexture(p,...) record(p,2)
#define gDPSetTextureFilter(p,...) record(p,2)
#define gDPLoadTextureBlock_4b(p,texture,...) ((void)(texture),record(p,2))
static const char object_spot07_object_DL_000460[]="upper", object_spot07_object_DL_000BE0[]="lower";
static int poolCalls, expectedLower;
static void SceneWater_DrawDomainPool(PlayState* play, const void* list) {
    assert(play->state.gfxCtx->polyXlu.p==commands && !poolCalls++);
    assert(list==(expectedLower ? object_spot07_object_DL_000BE0 : object_spot07_object_DL_000460));
}
#include "mods/zora_cascade.h"
int main(void) {
    static Vtx sheet[ZORA_CASCADE_ROWS*(ZORA_CASCADE_LANES+1)];
    static Vtx first[ZORA_IMPACT_VERTICES], second[ZORA_IMPACT_VERTICES];
    for(int type=0;type<2;type++) {
        const ZoraCascadeProfile p=ZoraCascade_DomainProfile(type);
        ZoraCascade_MakeSheet(&p,sheet,300.f);
        assert(sheet[0].v.ob[1]==(int)p.top);
        assert(sheet[ZORA_CASCADE_LANES].v.ob[1]==(int)p.top);
        const int last=(ZORA_CASCADE_ROWS-1)*(ZORA_CASCADE_LANES+1);
        assert(sheet[last].v.ob[1]==(int)p.base);
        assert(sheet[last].v.ob[2]==(int)p.front);
        assert(sheet[last+ZORA_CASCADE_LANES].v.ob[0]-sheet[last].v.ob[0]==(int)p.footWidth);
        assert(sheet[ZORA_CASCADE_LANES/2].v.cn[3]>sheet[0].v.cn[3]);
        ZoraCascadeBounds b;
        assert(ZoraCascade_Bounds(sheet,sizeof(sheet)/sizeof(sheet[0]),&b));
        ZoraCascadeImpact impact=ZoraCascade_Impact(&b);
        assert(impact.width>=p.footWidth*.9f && impact.drop>=p.top-p.base-1.f);
        ZoraCascade_MakeImpact(&impact,first,3.2f,1.f,21);
        ZoraCascade_MakeImpact(&impact,second,3.2f,1.f,21);
        assert(!memcmp(first,second,sizeof(first)));
        ZoraCascade_MakeImpact(&impact,second,3.5f,1.f,21);
        assert(memcmp(first,second,sizeof(first)));
        unsigned visible=0;
        for(unsigned k=0;k<ZORA_IMPACT_VERTICES;k++) {
            assert(first[k].v.ob[1]>=impact.y-1.f);
            visible+=first[k].v.cn[3]>0;
        }
        assert(visible>50);
        for(int j=0;j<ZORA_IMPACT_SHEETS;j++)
            for(int y=0;y<ZORA_IMPACT_ROWS;y++) for(int x=0;x<ZORA_IMPACT_LANES;x++) {
                int index=ZORA_IMPACT_BED_ROWS*ZORA_IMPACT_BED_COLUMNS+
                          (j*ZORA_IMPACT_ROWS+y)*ZORA_IMPACT_LANES+x;
                if(!x || !y || x==ZORA_IMPACT_LANES-1 || y==ZORA_IMPACT_ROWS-1) assert(!first[index].v.cn[3]);
            }
        unsigned drops=0;
        for(int k=0;k<ZORA_IMPACT_BED_COLUMNS;k++) assert(!first[k].v.cn[3]);
        for(int k=ZORA_IMPACT_VERTICES-ZORA_IMPACT_DROPS*10;k<ZORA_IMPACT_VERTICES;k+=5) {
            drops+=first[k].v.cn[3]>0;
            for(int e=1;e<5;e++) assert(!first[k+e].v.cn[3]);
        }
        assert(drops>0);
        ZoraCascade_MakeSheet(&p,sheet,1.f);
        int before=sheet[ZORA_CASCADE_LANES/2].v.tc[1];
        ZoraCascade_MakeSheet(&p,sheet,2.f);
        int delta=before-sheet[ZORA_CASCADE_LANES/2].v.tc[1];
        float repeats=ZoraCascade_Clamp((p.top-p.base)/(4.f*p.crestWidth),.39f,1.75f);
        float speed=delta*(p.top-p.base)*.1f/(4096.f*repeats);
        assert(speed>73.5f && speed<74.5f);
        ZoraCascade_MakeImpact(&impact,second,3.2f,0.f,21);
        for(unsigned k=0;k<ZORA_IMPACT_VERTICES;k++) assert(!second[k].v.cn[3]);
        for(int on=0;on<2;on++) for(int ice=0;ice<2;ice++) for(int fail=0;fail<2;fail++) {
            GraphicsContext gfx={{commands}};
            PlayState play={0}; play.state.gfxCtx=&gfx; play.gameplayFrames=81;
            enabled=on; frozen=ice; failAllocation=fail; used=loaded=triangles=0;
            poolCalls=0; expectedLower=type;
            int result=ZoraCascade_DrawDomain(&play,type);
            assert(result==(on&&!ice&&!fail));
            assert(poolCalls==result);
            if(!result) { assert(gfx.polyXlu.p==commands); continue; }
            int active=0,begin=0,foam=0,sheetDraws=0,foamDraws=0,profile=0;
            for(Gfx* v=commands;v<gfx.polyXlu.p;v++) {
                if(v->op==1 && v->arg==7) { assert(!active); ++begin; active=1; }
                if(v->op==1 && v->arg==FIELD_SURFACE_POLICY) {
                    assert(active && !sheetDraws && v->flags==FIELD_DOMAIN_CURTAIN);
                    ++profile;
                }
                if(v->op==1 && v->arg==8) { assert(active); active=0; }
                if(v->op==5) { assert(!active && !foam); foam=1; }
                if(v->op==6) assert(active && !foam);
                if(v->op==4) {
                    if(foam) { assert(!active); ++foamDraws; }
                    else { assert(active); ++sheetDraws; }
                }
            }
            for(int j=0;j<=ZORA_CASCADE_LANES;++j)
                assert(!arena[(ZORA_CASCADE_ROWS-1)*(ZORA_CASCADE_LANES+1)+j].v.cn[3]);
            assert(!active && begin==1 && profile==1 && triangles>400 && used<4096);
            assert(sheetDraws==(ZORA_CASCADE_ROWS-1)*ZORA_CASCADE_LANES);
            assert(foamDraws==(ZORA_IMPACT_BED_ROWS-1)*(ZORA_IMPACT_BED_COLUMNS-1)+
                   ZORA_IMPACT_SHEETS*(ZORA_IMPACT_ROWS-1)*(ZORA_IMPACT_LANES-1)+4*ZORA_IMPACT_DROPS);
        }
    }
    puts("PASS two native Domain profiles, deterministic masked spray, feathered drops, no second spray pass, zero strength, index/allocation guards");
}
'''


def main():
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        bridge = tmp / "libultraship/bridge/consolevariablebridge.h"
        bridge.parent.mkdir(parents=True)
        bridge.write_text("")
        (tmp / "mods").mkdir()
        (tmp / "mods/scene_water.h").write_text("")
        assets = tmp / "objects/object_spot07_object/object_spot07_object.h"
        assets.parent.mkdir(parents=True)
        assets.write_text('static const char object_spot07_object_Tex_004130[]="foam";\n'
                          'static const char object_spot07_object_Tex_004930[]="fall";\n')
        source = tmp / "test.c"
        source.write_text(TEST)
        output = tmp / "test"
        subprocess.run([os.environ.get("CC", "cc"), "-std=c17", "-O1", "-g",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-pie", "-no-pie",
                        "-I" + str(tmp), "-I" + str(ROOT / "soh"), "-I" + str(ROOT / "combo"),
                        "-I" + str(ROOT / "libultraship/include"), str(source), "-lm", "-o", str(output)], check=True)
        subprocess.run([str(output)], check=True, env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})


if __name__ == "__main__":
    main()
