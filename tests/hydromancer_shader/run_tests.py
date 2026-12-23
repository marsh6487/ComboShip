#!/usr/bin/env python3
"""Production packed-eye mask, cross-backend math parity and actual GLES compile.
Prism template expansion and the full platform/game builds remain separate checks.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
ROOT=Path(__file__).resolve().parents[2]
SHADERS=ROOT/'libultraship/src/fast/shaders'
def extract(path, name):
    s=path.read_text()
    return s.split('// HYDROMANCER '+name+' BEGIN')[1].split('// HYDROMANCER '+name+' END')[0].split('\n',1)[1]
def normalize(s):
    s=re.sub(r'//[^\n]*','',s)
    for a,b in [('float3','vec3'),('float2','vec2'),('lerp','mix'),('rsqrt','inversesqrt')]:
        s=re.sub(r'\b'+a+r'\b',b,s)
    return re.sub(r'\s+','',s)
paths=[SHADERS/'opengl/default.shader.glsl',SHADERS/'directx/default.shader.hlsl',SHADERS/'metal/default.shader.metal']
for name in ['WATER','EYE']:
    variants=[extract(p,name) for p in paths]
    assert normalize(variants[0])==normalize(variants[1])==normalize(variants[2])
    assert not re.search(r'\b(?:for|while|pow)\s*\(',re.sub(r'//[^\n]*','',variants[0]))
    assert variants[0].count('sin(')==(3 if name=='WATER' else 1)
    print('PASS identical GL/D3D/Metal '+name+' shader math',flush=True)
with tempfile.TemporaryDirectory(prefix='hydromancer-') as tmp:
    tmp=Path(tmp)
    src=tmp/'eye.cpp'
    src.write_text(r'''
#include "fast/hydromancer_eye_mask.h"
#include <array>
#include <cassert>
using namespace Fast;
int main() {
    constexpr int W=32,H=16,N=W*H*4;
    std::array<uint8_t,N> src{}, mask{}, out{};
    for(int i=0;i<N;i+=4){src[i]=100;src[i+1]=150;src[i+2]=200;src[i+3]=73;}
    // Two mirrored apertures: no glow target beyond the local edge.
    for(int y=6;y<10;y++) for(int x: {6,7,8,23,24,25}) {
        auto i=(y*W+x)*4;mask[i]=12;mask[i+1]=255;mask[i+2]=240;
    }
    assert(PackHydromancerEyes(out,src,mask,W,H,false,false));
    auto pixel=[&](int x,int y,int c){return out[(y*W+x)*4+c];};
    for(int y=0;y<H;y++) for(int x=0;x<W;x++){
        assert(pixel(x,y,0)==141 && pixel(x,y,3)==73);
        assert(pixel(x,y,1)==pixel(W-1-x,y,1));
        assert(pixel(x,y,2)==pixel(W-1-x,y,2));
    }
    assert(pixel(7,7,1)==243 && pixel(7,7,2)>100);
    assert(pixel(9,7,1)==0 && pixel(9,7,2)>0);
    assert(pixel(0,0,2)==0);
    mask.fill(0); // closed eye: no halo, no core, unchanged source alpha
    assert(PackHydromancerEyes(out,src,mask,W,H,false,false));
    for(int i=0;i<N;i+=4)assert(out[i+1]==0 && out[i+2]==0 && out[i+3]==73);
    mask[(7*W+7)*4+3]=255;
    assert(PackHydromancerEyes(out,src,mask,W,H,true,true));
    assert(pixel(7,7,1)==255 && pixel(7,7,3)==255);
    assert(pixel(8,7,3)==73); // no halo expands sprite coverage
    assert(!PackHydromancerEyes(out,src,mask,W-1,H,false,false));
}
''')
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++20','-Wall','-Wextra','-Werror',
        '-I'+str(ROOT/'libultraship/include'),str(src),'-o',str(tmp/'eye')],check=True)
    subprocess.run([str(tmp/'eye')],check=True)
    print('PASS mirrored aperture, soft symmetric halo, native luminance/alpha, closed blink and sprite coverage',flush=True)
    water=extract(paths[0],'WATER')
    eye=extract(paths[0],'EYE')
    for name in ('flow','lit_eye','unlit_eye'):
        (tmp/(name+'.vert')).write_text('#version 300 es\nprecision highp float;\nin vec4 pos; in vec3 n; out vec3 vNormal;\nvoid main(){gl_Position=pos;vNormal=n;}\n')
        shader='#version 300 es\nprecision highp float;\nin vec3 vNormal; out vec4 frag;\nuniform float phase;uniform vec4 albedo;\n'+water+eye+'\nvoid main(){'
        if name=='flow':shader+='vec3 rgb=hydroSurface(albedo.rgb,vNormal,gl_FragCoord.xy,phase).color;'
        elif name=='lit_eye':shader+='vec3 rgb=hydroEye(hydroSurface(vec3(albedo.r),vNormal,gl_FragCoord.xy,phase).color,albedo.rgb,phase);'
        else:shader+='vec3 rgb=hydroEye(mix(vec3(.035,.20,.29),vec3(.19,.55,.68),sqrt(clamp(albedo.r,0.,1.))),albedo.rgb,phase);'
        (tmp/(name+'.frag')).write_text(shader+'frag=vec4(rgb,albedo.a);}\n')
    subprocess.run([sys.executable,str(ROOT/'tests/cel_render_backends/compile_glsl.py'),str(tmp)],check=True)
for game,setting in [('soh','OOT'),('mm','MM')]:
    player=(ROOT/game/'src/overlays/actors/ovl_player_actor/z_player.c').read_text()
    assert player.count('HydromancerPreview_Push(')==1 and player.count('HydromancerPreview_Pop(')==1
    assert 'HYDROMANCER_PREVIEW_'+setting+'_CVAR' in player
assert 'CVarGetInteger(cvar, 0)' in (ROOT/'combo/render/HydromancerPreview.h').read_text()
for p in paths:
    assert 'hydromancer_refraction' not in p.read_text()
print('PASS default-off game preview scopes and no legacy refraction override')
subprocess.run([sys.executable, '-B', str(Path(__file__).with_name('living_materials.py'))], check=True)
