#!/usr/bin/env python3
"""Native stone-accessor truth table and caustic shader scope regression."""
from pathlib import Path
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
def extract(text, name):
    start = text.index('extern "C" s32 ' + name + '(')
    end = text.index('\n}', start) + 2
    return text[start:end]

with tempfile.TemporaryDirectory() as temp:
    tmp = Path(temp)
    for host, state in [('soh', 'gState'), ('mm', 'State()')]:
        text = (ROOT / host / 'mods/spiritual_stones/spiritual_stones.cpp').read_text()
        if host == 'mm':
            start = text.index('inline bool StoneOwned(')
            owned = text[start:text.index('\n}', start) + 2]
        else:
            owned = 'inline int StoneOwned(int i) { return (save.ootQuestItems >> (OOT_QUEST_KOKIRI_EMERALD+i)) & 1; }'
        functions = '\n'.join(extract(text, x) for x in ('SpiritualStone_KokiriWalkActive','SpiritualStone_GoronClimbActive','SpiritualStone_ZoraSwimActive'))
        fixture = r'''
#include <cassert>
#include <cstdio>
#include "combo/render/SpiritualStoneVfxPolicy.h"
using s32 = int;
enum { SPIRITUAL_STONE_KOKIRI, SPIRITUAL_STONE_GORON, SPIRITUAL_STONE_ZORA, SPIRITUAL_STONE_COUNT };
enum { OOT_QUEST_KOKIRI_EMERALD=18 };
static struct { unsigned ootQuestItems; } save;
static auto Nei_Save() { return &save; }
static struct { bool passive[3]; } gState;
static auto& State() { return gState; }
static bool enabled;
static bool StonesEnabled() { return enabled; }
''' + owned + '\n' + functions + r'''
int main() {
    for (unsigned owned=0; owned<8; ++owned) for (unsigned toggle=0; toggle<8; ++toggle)
    for (int master=0;master<2;++master) for (int graphics=0;graphics<2;++graphics) {
        save.ootQuestItems=owned<<OOT_QUEST_KOKIRI_EMERALD;
        enabled=master;
        for (int i=0;i<3;++i) gState.passive[i]=(toggle>>i)&1;
        unsigned mask=StoneVfx_EnabledMask(graphics, SpiritualStone_KokiriWalkActive(),
            SpiritualStone_GoronClimbActive(),SpiritualStone_ZoraSwimActive());
        assert(mask==(master&&graphics ? owned&toggle : 0));
        for(unsigned activity=0;activity<8;++activity) for(int local=0;local<2;++local)
        for(int hidden=0;hidden<2;++hidden) for(unsigned opacity: {0u,31u,32u,255u}) {
            unsigned visible=StoneVfx_VisibleMask(mask,local,hidden,opacity);
            assert(visible==(local&&!hidden&&opacity>=32 ? mask : 0));
            assert(StoneVfx_ActivityMask(mask,activity,0)==0);
            assert(StoneVfx_ActivityMask(mask,activity,1)==(mask&activity));
            assert(StoneVfx_Caustics(visible,activity)==bool(visible&activity&STONE_VFX_SAPPHIRE));
        }
    }
    assert(StoneVfx_HasRoom(128, 192, 64) && !StoneVfx_HasRoom(128, 191, 64));
    assert(!StoneVfx_HasRoom(192, 128, 64) && !StoneVfx_HasRoom(UINTPTR_MAX-3, UINTPTR_MAX, 4));
    assert(!StoneVfx_Live(10,10,0) && StoneVfx_Live(10,10,1) && !StoneVfx_Live(11,10,1));
    assert(StoneVfx_Live(1,0xffffffffu,3) && !StoneVfx_Live(2,0xffffffffu,3));
}
'''
        (tmp/'fixture.cpp').write_text('#include <initializer_list>\n'+fixture)
        subprocess.run([os.environ.get('CXX','c++'), '-std=c++17', '-I'+str(ROOT),str(tmp/'fixture.cpp'),'-o',str(tmp/'fixture')],check=True)
        subprocess.run([str(tmp/'fixture')],check=True)
        print('PASS', host, 'real gameplay accessors: ownership, toggle, master, graphics, body visibility, activity and expiry', flush=True)
    shaders = ROOT/'libultraship/src/fast/shaders'
    for backend,ext in [('opengl','glsl'),('directx','hlsl'),('metal','metal')]:
        text=(shaders/backend/('default.shader.'+ext)).read_text()
        block=text.split('@if(o_spiritual_caustic)',1)[1].split('@end',1)[0]
        assert all(part in block for part in (('shadowEyePhase' if backend=='metal' else 'shadow_eye_phase'),'c1','c2','0.16,0.34,0.40'))
        assert 'texel.a =' not in block and 'texel.w =' not in block
        if backend=='opengl':
            (tmp/'caustic.vert').write_text('#version 300 es\nprecision highp float;\nin vec4 pos; void main(){gl_Position=pos;}\n')
            (tmp/'caustic.frag').write_text('#version 300 es\nprecision highp float;\nuniform float shadow_eye_phase,noise_scale; out vec4 frag; void main(){vec4 texel=vec4(0.3,0.4,0.5,0.8);\n'+block+'\nfrag=texel;}')
    subprocess.run([sys.executable,str(ROOT/'tests/cel_render_backends/compile_glsl.py'),str(tmp)],check=True)
    print('PASS GLSL caustic compilation; HLSL and Metal matching scope/alpha contract',flush=True)
