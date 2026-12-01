#!/usr/bin/env python3
"""Check magic jar cosmetics and the geometry of the shared energy pass."""
from pathlib import Path
import os, subprocess, sys, tempfile
ROOT = Path(__file__).resolve().parents[2]
def body(text, name):
    start = text.rfind('\n', 0, text.index(name+'('))+1
    brace = text.index('{', start); end=brace+1; depth=1
    while depth:
        depth += (text[end]=='{')-(text[end]=='}'); end+=1
    return text[start:end]
owner = (ROOT/'combo/menu/ComboItemDrawOOT.h').read_text()
host = (ROOT/'combo/menu/ComboForeignDrawMM.h').read_text()
assert 'OOT_DescribeMagicJar(' in owner, 'missing donor magic cosmetic export'
assert 'MM_DrawForeignMagicJarDList(' in host, 'missing MM magic cosmetic submission'
fixture = r'''
#include "combo/menu/ComboMagicJarDraw.h"
#include <cassert>
#include <cstdint>
#include <vector>
#include "combo/menu/ComboItemDrawABI.h"
#include "combo/menu/ComboMagicJarEnergy.h"
using s16=int16_t;
struct Color_RGB8 {uint8_t r,g,b;};
struct Gfx {int op=0; uint8_t r=0,g=0,b=0;};
constexpr int GID_MAGIC_SMALL=1, GID_MAGIC_LARGE=2;
#define CVAR_COSMETIC(x) x
bool changed=false, custom=false, loaded=false;
Color_RGB8 liveColor{230,93,171};
int CVarGetInteger(const char*,int) {return changed;}
Color_RGB8 CVarGetColor24(const char*,Color_RGB8) {return {230,93,171};}
Color_RGB8 CwLiveCosmeticColor(const char*,Color_RGB8) {return liveColor;}
int32_t OOT_MagicJarUsesCustomAsset(const char*) {loaded=true;return custom;}
void grayColor(Gfx*p,uint8_t r,uint8_t g,uint8_t b) {*p={1,r,g,b};}
#define gDPSetGrayscaleColor(p,r,g,b,a) grayColor(p,r,g,b)
#define gSPGrayscale(p,on) (*(p)=Gfx{on?2:4})
#define gSPDisplayList(p,dl) ((void)(dl), *(p)=Gfx{3})
'''
checks = r'''
int main() {
 for(bool change:{false,true}) for(bool alt:{false,true}) for(int id:{GID_MAGIC_SMALL,GID_MAGIC_LARGE,9}) {
  changed=change;custom=alt;loaded=false;
  CwItemDrawInfo info{};info.dlists[0]="__OTR__magic";info.dlistCount=1;
  OOT_DescribeMagicJar(id,&info);
  bool tint=change&&alt&&id!=9;
  assert((info.primColorOpa[3]!=0)==tint);
  if(id!=9) {
   assert(info.drawKind==CW_DRAW_KIND_MAGIC_JAR&&info.stateDependent==2 && info.itemShimmer);
   assert(info.itemShimmerColor[0]==(change?230:0) && info.itemShimmerColor[1]==(change?93:200));
  }
  else assert(info.drawKind==CW_DRAW_KIND_SIMPLE);
  Gfx commands[8];Gfx*end=MM_DrawForeignMagicJarDList(commands,"__OTR__@oot:magic",info.primColorOpa);
  if(tint) {assert(end==commands+4);assert(commands[0].op==1&&commands[0].r==230&&commands[0].g==93&&commands[0].b==171);
   assert(commands[1].op==2&&commands[2].op==3&&commands[3].op==4);}
  else {assert(end==commands+1&&commands[0].op==3);}
 }
 changed=true; custom=true; CwItemDrawInfo animated{}; animated.dlists[0]="__OTR__magic";
 liveColor={12,210,250}; OOT_DescribeMagicJar(GID_MAGIC_LARGE,&animated);
 assert(animated.itemShimmerColor[0]==12 && animated.itemShimmerColor[1]==210 && animated.itemShimmerColor[2]==250);
 assert(animated.primColorOpa[0]==animated.itemShimmerColor[0]);
 // The mesh follows the selected native or TP model's rim and has a clean period.
 constexpr uint8_t green[4]={0,200,0,255};
 constexpr uint8_t violet[4]={230,93,171,255};
 const NeiGi::Basis camera{};
 for (unsigned frame=0; frame<160; ++frame) {
  const auto native=NeiGi::SampleMagicJarEnergy(frame,camera,31,true,green);
  const auto altLarge=NeiGi::SampleMagicJarEnergy(frame,camera,53,true,green);
  const auto repeated=NeiGi::SampleMagicJarEnergy(frame+160,camera,31,true,green);
  const auto altSmall=NeiGi::SampleMagicJarEnergy(frame,camera,19,false,violet);
  assert(native.count==108&&altLarge.count==native.count&&altSmall.count==native.count);
  bool hasRibbon=false, hasEmbers=false;
  for (size_t i=0; i<native.count; ++i) {
   const auto v=native.vertices[i], alt=altLarge.vertices[i], repeat=repeated.vertices[i];
   const auto small=altSmall.vertices[i];
   assert(std::abs(alt.p.y-v.p.y-22.f)<.001f&&alt.p.x==v.p.x&&alt.p.z==v.p.z);
   assert(v.p.x==repeat.p.x&&v.p.y==repeat.p.y&&v.p.z==repeat.p.z&&v.alpha==repeat.alpha);
   assert(v.p.y>=29.5f&&v.p.y<61.f&&v.alpha<=145);
   assert(small.p.y>=17.5f&&small.p.y<45.f&&small.rgb!=v.rgb);
   hasRibbon |= i<72&&v.alpha>64;
   hasEmbers |= i>=72&&v.alpha>80;
  }
  assert(hasRibbon&&hasEmbers);
 }
}
'''
with tempfile.TemporaryDirectory(prefix='foreign-magic-') as td:
    source=Path(td)/'test.cpp';source.write_text(fixture+body(owner,'OOT_DescribeMagicJar')+'\n'+body(host,'MM_DrawForeignMagicJarDList')+checks)
    flags=['-std=c++20','-Wall','-Wextra','-I'+str(ROOT)]
    if '--sanitize' in sys.argv:flags += ['-fsanitize=address,undefined','-fno-omit-frame-pointer','-g']
    binary=Path(td)/'test';subprocess.run([os.environ.get('CXX','c++'),*flags,str(source),'-o',str(binary)],check=True);subprocess.run([str(binary)],check=True)
print('PASS magic jar tint scope and rim-local energy geometry')
