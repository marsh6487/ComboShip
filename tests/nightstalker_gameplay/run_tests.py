#!/usr/bin/env python3
"""Focused action cadence, target identity, and native adapter invariants."""
from pathlib import Path
import os,re,subprocess,tempfile
root=Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'nightstalker'
    subprocess.run([os.environ.get('CC','cc'),'-std=c11','-Wall','-Wextra','-Werror','-I'+str(root),
                    str(Path(__file__).with_name('test_actions.c')),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
inc=(root/'combo/gameplay/nightstalker/NightstalkerPlayer.inc').read_text()
assert inc.count('ItemMagic_Consume(')==1 and inc.count('ItemMagic_HasEnough(')==1
assert 'Actor_Spawn(' not in inc and 'Actor_ApplyDamage(' not in inc
assert 'CollisionCheck_SetOC(' not in inc and 'DMG_LIGHT_ARROW' not in inc
for token in ('HydroEnabled()', 'HydroReset(p)', 'LuminaryReset(p)', 'SoulweaverReset(p)', 'ZephyrReset(p)',
              'QUEST_MEDALLION_SHADOW','OOT_QUEST_MEDALLION_SHADOW','ITEM_MEDALLION_SHADOW',
              'NightstalkerNativeCanAct(play,p)', 'LuminarySafePoly(play,p->actor.floorPoly',
              'NightstalkerPath(play,p,from,to)', 'LuminaryDoorClear(play,from,to)', 'ZephyrDryFloor(play,sample',
              'NightstalkerSingleRoom(play)', 'LuminaryValidateTargetContext(play,p,candidate,out,0',
              'NightstalkerLiveTarget(play,sNightstalker.ambushTarget', 'SwitchHook_ShiftActorColliders',
              'NightstalkerStrikeAllowed(s->registered,s->frame,play->gameplayFrames',
              'target==s->intended&&target->id==s->id','ZephyrEnemy(play,a)',
              'NightstalkerVeilProtects(&sNightstalker.actions', 'NightstalkerDashMoving(&sNightstalker.actions)',
              'NightstalkerFilter(pad,BTN_B|BTN_R)', 'sNightstalker.trailCount==10'):
    assert token in inc,token
assert inc.count('p->actor.world.pos=p->actor.prevPos=target;')==1
move=inc.split('static void NightstalkerBeforeMove(',1)[1].split('/* Native 20 Hz',1)[0]
assert 'p->actor.world.pos=' not in move and 'NightstalkerPath' in move
draw=inc.split('static void NightstalkerDraw(',1)[1]
assert 'NightstalkerActions_Tick' not in draw and 'CollisionCheck_SetAT' not in draw
pose=(root/'combo/gameplay/nightstalker/NightstalkerPoseFrames.h').read_text()
for name,n in [('Activate',29),('SlashR',26),('SlashL',26),('Gather',19),('Rupture',13),('Dash',19),('Veil',31),('Ambush',28)]:
    assert f'sNightstalker{name}Frames[{n}][16]' in pose
assert 'sNightstalkerPoseLimbs[]={2,3,4,5,6,7,8,9,10,11,14,15,16,17,18,19}' in ''.join(pose.split())
for host in ('soh','mm'):
    play=(root/host/'src/code/z_play.c').read_text()
    start=play.index('gameplayFrames++')
    assert start<play.index('CollisionCheck_AT(',start)<play.index('Actor_UpdateAll(',start)
print('PASS: one-time entry, R3 whole-body pose frames, bounded native dash/ambush, scoped enemy sword damage and Veil, read-only draw')
