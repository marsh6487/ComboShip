#!/usr/bin/env python3
"""Execute production native drop functions and foreign metadata/cache boundaries.

Engine resource/GPU boundaries are stand-ins; original model submissions and
matrix operations execute. This cannot establish in-game effect size or layout.
"""
from pathlib import Path
import os
import re
import subprocess
import tempfile
from native_regressions import ROOT, function


def compile_run(code, name):
    with tempfile.TemporaryDirectory(prefix='collectible-draw-') as tmp:
        src=Path(tmp)/'draw.cpp'; src.write_text(code)
        out=Path(tmp)/'draw'
        subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-Wall','-Wextra','-Werror','-Wno-unused-variable','-Wno-unused-parameter','-I',str(ROOT/'combo/menu'),str(src),'-o',str(out)],check=True)
        subprocess.run([str(out)],check=True)
    print(name)


def native(mm):
    game='mm' if mm else 'soh'
    text=(ROOT/game/'src/code/z_en_item00.c').read_text()
    names=['EnItem00_DrawRupee','EnItem00_DrawHeartContainer','EnItem00_DrawHeartPiece']
    body=re.sub(r'\bthis\b', 'self', '\n'.join(function(text,n) for n in names))
    draw=(ROOT/game/'src/code/z_draw.c').read_text()
    yellow_draw='MM_ComboYellowRupee_DrawDrop3D' if mm else 'ComboYellowRupee_DrawDrop3D'
    body+='\n'+'\n'.join(function(draw,n) for n in (
        'GetItem_DrawSmallRupeeWithColor','GetItem_DrawSmallRupee',yellow_draw))
    code=r'''
#define COMBO_BUILD
#include <cassert>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>
using s32=int32_t; using s16=int16_t; using u8=uint8_t;
struct Color_RGB8 { uint8_t r,g,b; };
struct PlayState { struct { void* gfxCtx=nullptr; } state; int objectCtx; };
struct EnItem00 { struct { int params; int objectSlot; } actor; uint8_t isYellowRupee=0; };
int enabled=0, stars=0, draws=0, palette=-1;
bool gray=false;
int tintedDraws=0;
std::array<int,4> tint{};
std::array<int,4> selectedYellow={242, 207, 41, 255};
std::vector<uintptr_t> submitted, renderOrder;
enum RenderCommand { SetPrimitive=1, SetEnvironment };
std::vector<std::array<int,4>> prim, env;
std::vector<int> lod;
const void* lastTexture=nullptr;
#ifdef COMBO_COLLECTIBLE_SHIMMER_HOST_MM
const char* missingModel=nullptr;
#endif
float matrix=1, starMatrix=0; std::vector<float> stack;
int buffer[1000]; int* POLY_OPA_DISP=buffer; int* POLY_XLU_DISP=buffer+500;
void Matrix_Push() { stack.push_back(matrix); }
void Matrix_Pop() { assert(!stack.empty()); matrix=stack.back(); stack.pop_back(); }
void Matrix_Scale(float a,float b,float c,int) { assert(a==b && b==c); matrix*=a; }
enum { MTXMODE_APPLY, G_MTX_MODELVIEW, G_MTX_LOAD, OBJECT_GI_HEARTS };
enum { GID_RUPEE_GREEN=10,GID_RUPEE_BLUE,GID_RUPEE_RED,GID_RUPEE_PURPLE,GID_RUPEE_GOLD,GID_RUPEE_HUGE,GID_RUPEE_SILVER,GID_HEART,GID_RECOVERY_HEART,GID_HEART_CONTAINER,GID_HEART_PIECE };
enum { ITEM00_RUPEE_GREEN=0,ITEM00_RUPEE_BLUE=1,ITEM00_RUPEE_RED=2,ITEM00_RUPEE_ORANGE=0x13,ITEM00_RUPEE_HUGE=0x13,ITEM00_RUPEE_PURPLE=0x14 };
int CVarGetInteger(const char* key,int fallback) { return std::string(key)=="gEnhancements.CollectibleShimmer"?enabled:fallback; }
Color_RGB8 CVarGetColor24(const char*,Color_RGB8 c) { return c; }
#define OPEN_DISPS(ctx)
#define CLOSE_DISPS(ctx)
#define Gfx_SetupDL_25Opa(ctx) ((void)0)
#define Gfx_SetupDL_25Xlu(ctx) ((void)0)
#define Gfx_SetupDL25_Opa(ctx) ((void)0)
#define Gfx_SetupDL25_Xlu(ctx) ((void)0)
#define func_8002EBCC(a,p,i) ((void)0)
#define func_8002ED80(a,p,i) ((void)0)
#define func_800B8050(a,p,i) ((void)0)
#define func_800B8118(a,p,i) ((void)0)
#define MATRIX_NEWMTX(ctx) 0
#define MATRIX_FINALIZE_AND_LOAD(p,ctx) ((void)(p))
#define gSPMatrix(p,m,f) ((void)(p))
#define MIN(x,y) std::min((x),(y))
#define gDPSetPrimColor(p,m,l,r,g,b,a) ((void)(p),renderOrder.push_back(SetPrimitive),prim.push_back({(r),(g),(b),(a)}),lod.push_back(l))
#define gDPSetEnvColor(p,r,g,b,a) ((void)(p),renderOrder.push_back(SetEnvironment),env.push_back({(r),(g),(b),(a)}))
#define gDPSetGrayscaleColor(p,r,g,b,a) ((void)(p),tint={(r),(g),(b),(a)})
#define gSPGrayscale(p,e) ((void)(p),gray=(e))
#define gSPSegment(p,s,t) ((void)(p),lastTexture=(t))
#define gSPDisplayList(p,d) ((void)(p),++draws,tintedDraws+=gray,renderOrder.push_back((d)),submitted.push_back((d)))
#define SEGMENTED_TO_VIRTUAL(t) (t)
#define Lib_SegmentedToVirtual(t) (t)
#define CVAR_COSMETIC(x) "gCosmetics." x
int gRupeeDL,gHeartPieceExteriorDL,gHeartContainerInteriorDL,gHeartPieceInteriorDL,gGiHeartBorderDL,gGiHeartContainerDL;
using TexturePtr=const void*;
TexturePtr sRupeeTex[5],sRupeeTextures[5];
const char gRupeeLightBlueTex[]="Unedited Light Blue";
struct { uintptr_t dlists[4], drawResources[4]; } sDrawItemTable[32];
int Object_GetSlot(int*,int) { return 7; }
int* GetItem_DrawDListWithCosmetics(int* p,int,int) { ++draws; return p; }
'''
    code='#include <string>\n'+code
    if mm:
        code='#define COMBO_COLLECTIBLE_SHIMMER_HOST_MM\n'+code
        code+='int* ResourceMgr_LoadGfxByName(const char* path) { return path==missingModel ? nullptr : buffer; }\n'
    code+='#include "ComboCollectibleShimmerHost.h"\n'
    code+=r'''
extern "C" void OOT_SampleCollectibleShimmerColor(int32_t p,uint8_t c[4]) {
    palette=p;
    if(p==CW_COLLECTIBLE_YELLOW) {
        std::copy(selectedYellow.begin(),selectedYellow.end(),c);
    } else {
        c[0]=17; c[1]=81; c[2]=204; c[3]=255;
    }
}
extern "C" void MM_SampleCollectibleShimmerColor(int32_t p,uint8_t c[4]) { OOT_SampleCollectibleShimmerColor(p,c); }
extern "C" void NeiGi_DrawTintedShimmerOverlay(PlayState*,const uint8_t c[4],const char*) {
    if(palette==CW_COLLECTIBLE_YELLOW)
        assert(std::equal(selectedYellow.begin(),selectedYellow.end(),c));
    else
        assert(c[0]==17 && c[1]==81 && c[2]==204);
    ++stars; starMatrix=matrix;
}
'''+body+r'''
void near(float a,float b) { assert(a-b<0.00001f && b-a<0.00001f); }
int main() {
    PlayState play{}; EnItem00 actor{{ITEM00_RUPEE_GREEN,7}};
    for(int on : {0,1}) {
        enabled=on;
        for(const auto& pair : { std::pair<int,int>{ITEM00_RUPEE_GREEN,0},{ITEM00_RUPEE_BLUE,1},{ITEM00_RUPEE_RED,2},{ITEM00_RUPEE_PURPLE,3},{ITEM00_RUPEE_ORANGE,4} }) {
            matrix=.015f; stars=draws=0; actor.actor.params=pair.first;
            EnItem00_DrawRupee(&actor,&play);
            assert(stars==on && draws==1 && stack.empty()); near(matrix,.015f);
            if(on) { assert(palette==pair.second); near(starMatrix,pair.second<3?.375f:.2625f); }
        }
        actor.actor.params=ITEM00_RUPEE_BLUE; actor.isYellowRupee=1;
        matrix=.015f; stars=draws=tintedDraws=0;
        EnItem00_DrawRupee(&actor,&play);
        assert(stars==on && draws==1 && tintedDraws==1 && !gray && tint==selectedYellow);
        assert(palette==CW_COLLECTIBLE_YELLOW && stack.empty());
        near(matrix,.015f);
        if(on) near(starMatrix,.375f);
'''
    if mm:
        code+='        assert(lastTexture==gRupeeLightBlueTex);\n'
    code+=r'''
        actor.isYellowRupee=0;
        matrix=.015f; stars=draws=tintedDraws=0;
        EnItem00_DrawRupee(&actor,&play);
        assert(stars==on && draws==1 && tintedDraws==0 && !gray);
        if(on) assert(palette==CW_COLLECTIBLE_BLUE);
        matrix=.02f; stars=draws=0;
        EnItem00_DrawHeartPiece(&actor,&play);
        assert(stars==on && draws==1 && stack.empty()); near(matrix,.02f);
        if(on) { assert(palette==6); near(starMatrix,.42f); }
        matrix=.02f; stars=draws=0;
        EnItem00_DrawHeartContainer(&actor,&play);
        assert(stars==on && draws==2 && stack.empty());
'''
    code+=('        near(matrix,.4f);\n' if mm else '        near(matrix,.02f);\n')
    code+='        if(on) { assert(palette==6); near(starMatrix,.4f); }\n    }\n'
    if mm: code+='    actor.actor.objectSlot=3; enabled=1; stars=draws=0; matrix=.02f; EnItem00_DrawHeartContainer(&actor,&play); assert(stars==0 && draws==0); near(matrix,.02f);\n'
    code+=r'''
    sDrawItemTable[GID_RUPEE_BLUE]={{40,41,42,43},{40,41,42,43}};
    const std::vector<uintptr_t> blueModel={41,40,43,42};
    const std::vector<uintptr_t> yellowCommands={41,SetPrimitive,SetEnvironment,40,43,SetPrimitive,SetEnvironment,42};
    const std::array<std::array<int,4>,3> colors = {{{COMBO_YELLOW_RUPEE_DEFAULT_RGB,255}, {18,1,56,255}, {0,0,0,255}}};
    for(const auto& color : colors) {
        selectedYellow=color;
        for(int on : {0,1}) {
            enabled=on; matrix=25.f; stars=tintedDraws=0;
            submitted.clear(); renderOrder.clear(); prim.clear(); env.clear(); lod.clear();
            '''+yellow_draw+r'''(&play);
            assert(submitted==blueModel && renderOrder==yellowCommands);
            assert(stars==on && palette==CW_COLLECTIBLE_YELLOW);
            // Preserve Kin's separate white shine; its colored passes get only the chosen RGB.
            assert(!gray && tintedDraws==0);
            assert((lod==std::vector<int>{0,0}));
            assert((prim==std::vector<std::array<int,4>>{color,color}));
            assert((env==std::vector<std::array<int,4>>{
                {color[0]/2,color[1]/2,color[2]/2,255},
                {color[0]*3/4,color[1]*3/4,color[2]*3/4,255}}));
            assert(stack.empty()); near(matrix,25.f);
            if(on) near(starMatrix,25.f);
        }
    }
    submitted.clear(); renderOrder.clear(); prim.clear(); env.clear(); lod.clear();
    GetItem_DrawSmallRupee(&play,GID_RUPEE_BLUE);
    assert(submitted==blueModel && renderOrder==blueModel && prim.empty() && env.empty() && lod.empty());
'''
    if mm: code+=r'''
    missingModel=(const char*)sDrawItemTable[GID_RUPEE_BLUE].drawResources[0];
    submitted.clear(); stars=0; matrix=25.f;
    MM_ComboYellowRupee_DrawDrop3D(&play);
    assert(submitted.empty() && stars==0 && stack.empty()); near(matrix,25.f);
'''
    code+='}\n'
    compile_run(code,game+': native drop type/color, single overlay, bounded scale/matrix and object guard passed')


def foreign(mm):
    host='MM' if mm else 'OOT'
    source=(ROOT/f'combo/menu/ComboForeignDraw{host}.h').read_text()
    field=re.search(r'(?m)^    (?:bool|int32_t) itemShimmer = [^;]+;',source).group()
    assign=re.search(r'(?m)^    info.itemShimmer = [^;]+;',source).group()
    # Execute the actual cached field declaration and transfer; bool narrowing
    # would erase the explicit-tint mode while still producing a visible effect.
    code='''#include <cassert>\n#include "ComboCollectibleShimmer.h"\nstruct Info {\n'''+field+'''\n};
int main() { Info info; struct { int32_t itemShimmer; } raw;
for(int32_t mode : {0,1,2}) { raw.itemShimmer=mode;
'''+assign+'''\nassert(info.itemShimmer==mode); } }\n'''
    code='#include <initializer_list>\n'+code
    compile_run(code,host+': foreign cache preserves disabled, legacy and explicit-tint modes')
    provider=(ROOT/f'combo/menu/ComboItemDraw{host}.h').read_text()
    if mm:
        start=provider.index('    if (!wallet) {',provider.index('static int32_t MM_FillItemDrawInfo('))
        stop=provider.index('    if (it->second.drawId == GID_CHATEAU)',start)
        setup='struct Entry { struct { int drawId=1; } second; } entry; auto* it=&entry;'
    else:
        start=provider.index('    const int32_t nativeShimmer = GetItem_GetShimmerColor(')
        stop=provider.index('    // Apply after native eligibility',start)
        setup='struct { int gid=1; } gi; uint8_t nativeShimmerColor[4]={};'
    boundary=provider[start:stop]
    if mm:
        jar_start=boundary.index('    if (it->second.drawId == GID_MAGIC_JAR_SMALL')
        jar_end=boundary.index('    if (ComboCollectibleShimmer_ProfileForDrawId',jar_start)
        boundary=boundary[:jar_start]+boundary[jar_end:]
    code = r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include "ComboCollectibleShimmer.h"
using s16 = int16_t;
int mode = 0;
bool wallet = false;
int GetItem_GetShimmerColor(s16 id, uint8_t color[4]) {
    assert(id == 1 && !wallet);
    const uint8_t sample[4] = {13, 97, 241, 255};
    std::memcpy(color, sample, sizeof(sample));
    return mode;
}
int ComboCollectibleShimmer_ProfileForDrawId(s16 id) {
    assert(id == 1);
    return 0;
}
struct Raw {
    int32_t itemShimmer = 0;
    int32_t stateDependent = 0;
    uint8_t itemShimmerColor[4] = {};
};
void fill(Raw* out) {
''' + setup + '\n' + boundary + '}\n'
    code += r'''
int main() {
    Raw out;
    fill(&out);
    assert(out.itemShimmer == 0 && out.stateDependent == 2);
    mode = 2;
    fill(&out);
    assert(out.itemShimmer == 2 && out.stateDependent == 2 && out.itemShimmerColor[0] == 13);
    mode = 0;
    out = Raw{};
    fill(&out);
    assert(out.itemShimmer == 0 && out.stateDependent == 2);
'''
    if mm:
        code += r'''
    wallet = true;
    out.itemShimmer = 2;
    out.itemShimmerColor[0] = 255;
    fill(&out);
    assert(out.itemShimmer == 2 && out.itemShimmerColor[0] == 255);
'''
    code += '}\n'
    compile_run(code,host+': foreign descriptor retains mode2 and refreshes off/on/owner-color')



if __name__=='__main__':
    native(False); native(True); foreign(False); foreign(True)
