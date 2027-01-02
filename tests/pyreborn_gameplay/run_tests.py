#!/usr/bin/env python3
"""Focused Pyreborn action timing, damage scope and read-only renderer checks."""
from pathlib import Path
import os, re, subprocess, tempfile
root=Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'pyreborn'
    subprocess.run([os.environ.get('CC','cc'),'-std=c11','-Wall','-Wextra','-Werror','-I'+str(root),
                    str(Path(__file__).with_name('test_actions.c')),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
inc=(root/'combo/gameplay/pyreborn/PyrebornPlayer.inc').read_text()
assert inc.count('ItemMagic_Consume(')==1 and inc.count('ItemMagic_HasEnough(')==1
assert 'Actor_Spawn(' not in inc and 'Actor_ApplyDamage(' not in inc and 'CollisionCheck_SetOC(' not in inc
assert 'p->actor.world.pos=' not in inc and 'p->actor.prevPos=' not in inc
for token in ('HydroEnabled()', 'HydroReset(p)', 'LuminaryReset(p)', 'SoulweaverReset(p)', 'ZephyrReset(p)', 'NightstalkerReset(p)',
              'QUEST_MEDALLION_FIRE','OOT_QUEST_MEDALLION_FIRE','ITEM_MEDALLION_FIRE','NightstalkerNativeCanAct(play,p)',
              'LuminaryGrounded(p)','LuminarySafePoly(play,p->actor.floorPoly','ZephyrDryFloor(play,*out',
              'LuminaryDoorClear(play,from,to)','PyrebornPlacePoint(play,p','PyrebornClear(play,sPyreborn.trailLast,pos',
              'NightstalkerNativeTarget(p)','PyrebornStrikeAllowed(s->registered,s->frame,play->gameplayFrames',
              'target==s->intended&&target->id==s->id','ZephyrEnemy(play,a)','DMG_MAGIC_FIRE','DMG_FIRE_ARROW',
              'PyrebornFilter(pad,BTN_B|BTN_R)','PyrebornFirePulse(play->gameplayFrames)',
              'sPyreborn.wall[i]=(PyrebornFire){verified[i],PYREBORN_FIREWALL_LIFE}',
              'sPyreborn.trail[slot]=(PyrebornFire){pos,PYREBORN_CINDER_LIFE}'):
    assert token in inc,token
use=inc.split('static int PyrebornUseItem(',1)[1].split('static int PyrebornEnemy(',1)[0]
assert 'BTN_L' in use and 'return 0' in use
assert 'ItemMagic_Consume' not in inc.split('static void PyrebornBeginInput(',1)[1]
draw=inc.split('static void PyrebornDraw(',1)[1]
assert 'PyrebornActions_Tick' not in draw and 'CollisionCheck_SetAT' not in draw
assert 'lobes,n,sPyreborn.drawOrigin' in draw and 'sPyreborn.drawOrigin=p->actor.world.pos' in use
assert inc.count('FrameInterpolation_RecordOpenChild(')==inc.count('FrameInterpolation_RecordCloseChild()')==1
assert inc.count('gDPLoadTextureBlock(')==1 and 'G_IM_SIZ_32b' in inc and '32,32,0,G_TX_CLAMP' in inc
pose=(root/'combo/gameplay/pyreborn/PyrebornPoseFrames.h').read_text()
for name,n in [('Activate',33),('Lash',34),('Gather',18),('Eruption',20),('Cinder',10),('WallAim',9),('WallCast',27)]:
    assert f'sPyreborn{name}Frames[{n}][16]' in pose
assert 'sPyrebornPoseLimbs[]={2,3,4,5,6,7,8,9,10,11,14,15,16,17,18,19}' in ''.join(pose.split())
tex=(root/'combo/gameplay/pyreborn/PyrebornFlameFrames.h').read_text()
assert 'sPyrebornFlameFrames[8][4096]' in tex
pixels=re.findall(r'0x([0-9a-f]{2})',tex)
assert len(pixels)==8*4096
assert len(set(pixels[3::4]))>16 and '00' in pixels[3::4]
for host in ('soh','mm'):
    play=(root/host/'src/code/z_play.c').read_text()
    start=play.index('gameplayFrames++')
    assert start<play.index('CollisionCheck_AT(',start)<play.index('Actor_UpdateAll(',start)
print('PASS: one-time entry, 151 whole-body R3 poses, bounded world flame placement, native fire damage scope, R3 texture bake, read-only draw')
