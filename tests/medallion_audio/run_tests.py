#!/usr/bin/env python3
"""Actual shared loop helper, native call-site and cue-bank checks (not listening tests)."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
here = Path(__file__).resolve().parent
names = ('hydromancer', 'luminary', 'soulweaver', 'zephyr', 'nightstalker', 'pyreborn')
forms = {name: next((root / 'combo/gameplay' / name).glob('*Player.inc')).read_text() for name in names}

# Native SFX pointers must refer to per-loop storage, and refreshed loops stop
# via the same stable projected address. Exercise both compile guards.
with tempfile.TemporaryDirectory() as tmp:
    for host in ('soh', 'mm'):
        exe = Path(tmp) / host
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra', '-Werror',
                        '-I'+str(root), '-I'+str(root / host / 'include'),
                        *(['-DHYDRO_HOST_MM'] if host == 'mm' else []),
                        str(here/'test_loop.c'), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
        native = (root/host/'src/overlays/actors/ovl_player_actor/z_player.c').read_text()
        helper = '#include "combo/gameplay/medallion/MedallionAudio.inc"'
        assert native.count(helper) == 1
        assert native.index(helper) < native.index('#include "combo/gameplay/hydromancer/HydromancerPlayer.inc"')
        print('PASS', host, 'stable loop projection, refresh, ID/context change, cancellation, volume clamp')

# Parse concrete IDs plus both hosts' actual native bank definitions.
def identifiers(host):
    return {n:int(i,16) for n,i in re.findall(r'^#define\s+(NA_SE_[A-Z0-9_]+)\s+(0x[0-9A-Fa-f]+)\b',
             (root/host/'include/sfx.h').read_text(), re.M)}

oot,mm = (identifiers(h) for h in ('soh','mm'))
params = (root/'soh/src/code/audio_sound_params.c').read_text()
bank_arrays = ('Player','Item','Env','Enemy','System','Ocarina','Voice')
sizes = [len(re.findall(r'\{\s*0x[\da-fA-F]+\s*,\s*0x[\da-fA-F]+\s*\}',
                        re.search(r'SoundParams s'+b+r'BankParams\[\]\s*=\s*\{(.*?)\};',params,re.S)[1]))
         for b in bank_arrays]
mm_table = {}
for table in (root/'mm/include/tables/sfx').glob('*bank_table.h'):
    # Concrete symbolic names and numeric comments, not merely declarations.
    mm_table.update({n:int(i,16) for i,n in re.findall(r'/\*\s*(0x[0-9A-Fa-f]+)\s*\*/\s*DEFINE_SFX\(\s*(NA_SE_[A-Z0-9_]+)',table.read_text())})

all_ids = set(re.findall(r'\bNA_SE_[A-Z0-9_]+\b','\n'.join(forms.values())))
all_ids.update(('NA_SE_PL_WALK_WATER0','NA_SE_PL_JUMP_WATER0','NA_SE_PL_LAND_WATER0'))
for name in sorted(all_ids):
    assert name in oot and name in mm, name+' missing from one native header'
    bank=(oot[name]>>12)&0xF
    index=oot[name]&0x1FF
    assert bank < len(sizes) and index < sizes[bank], (name,bank,index)
    assert mm_table.get(name)==mm[name], (name,mm_table.get(name),mm[name])
    print(f'PASS {name}: OoT {oot[name]:04X} / MM {mm[name]:04X}')
print(f'PASS {len(all_ids)} concrete sound identifiers have parameters in both banks')
