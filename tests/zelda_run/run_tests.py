from pathlib import Path
import hashlib,os,re,struct,subprocess,tempfile
ROOT=Path(__file__).resolve().parents[2]

data=(ROOT/'combo/actors/ZeldaRunPoc8.h').read_text().split('kFrameData[][kWordsPerFrame] = {',1)[1].split('};',1)[0]
frames=[[int(word) for word in re.findall(r'-?\d+',frame)] for frame in re.findall(r'\{([^{}]*)\}',data)]
assert len(frames)==20 and all(len(frame)==67 for frame in frames)
motion=b''.join(struct.pack('<67h',*frame) for frame in frames)
assert hashlib.sha256(motion).hexdigest()=='be5036ae036d6617fcb7f0887330ebe8dec9279972b86c647135ce78399e57c9'
print('PASS built-in motion matches the accepted POC8 byte for byte',flush=True)

# Match the signed upper-pivot angles exported from both games' Din FreeRun clips.
pivots = (ROOT / 'combo/actors/DinSwordArms.h').read_text()
for track, digest in (
    ('kAdultRunPivot', 'ec709a024fd03e2492cb85ce1a622997e264abc66cb20d176a84f5f55180cc41'),
    ('kOutfitRunPivot', '08edfab633133553795f2c17dfe3932dccd17351962d0ffb13e5fb1c0bb304c8'),
):
    payload = pivots.split(track + '[] = {', 1)[1].split('};', 1)[0]
    angles = [int(v) for v in re.findall(r'-?\d+', payload)]
    assert hashlib.sha256(struct.pack('<60h', *angles)).hexdigest() == digest
print('PASS upright torso tracks match the standalone and seasonal Din packs', flush=True)

def block(source,name):
    match=re.search(r'static (?:bool|void\*{1,2}) '+name+r'\([^{}]*\)\s*\{',source)
    assert match,name
    end=match.end();depth=1
    while depth:
        depth+=(source[end]=='{')-(source[end]=='}');end+=1
    return source[match.start():end]
for host in ['soh','mm']:
    bridge=ROOT/host/('soh/Enhancements/cosmetics/ZeldaRun.cpp' if host=='soh' else '2s2h/Enhancements/Graphics/ZeldaRun.cpp')
    source=bridge.read_text()
    with tempfile.TemporaryDirectory(prefix='zelda-run-') as tmp:
        work=Path(tmp)
        (work/'native_eligibility.inc').write_text('\n'.join(block(source,name) for name in ('ZeldaRun_Adult','ZeldaRun_GerudoPoc14','ZeldaRun_Eligible','ZeldaRun_UsesDinGrip','ZeldaRun_SwordSkeleton','ZeldaRun_IsLocomotionBlendTable')))
        renderer = ROOT / host / ('mods/items/logic/adult_link_render.cpp' if host=='mm' else 'mods/pak_loader/pak_loader.cpp')
        accessor = 'AdultLink_GetDrawSkeleton' if host=='mm' else 'PakLoader_GetDrawSkeleton'
        (work/'draw_rig.inc').write_text(block(renderer.read_text().replace('extern "C" void** '+accessor,'static void** '+accessor),accessor))
        private=(ROOT/'combo/actors/LinkLocomotionBridge.inc').read_text()
        gait = source[source.index('static const void* LinkLocomotion_FrameData'):source.index('#include "../../../../combo/actors/LinkLocomotionBridge.inc"')]
        (work/'private_locomotion.inc').write_text(gait + private[private.index('namespace {'):])
        flags=['-std=c++20','-DF3DEX_GBI_2','-DCOMBO_BUILD','-DLOG_LEVEL_GAME_PRINTS=0','-fno-pie','-no-pie',
               '-fsanitize=address,undefined','-fno-sanitize-recover=all']
        if host=='mm':flags+=['-DZELDA_TEST_MM','-DCONTROLLERBUTTONS_T=uint32_t']
        for p in ['',host,host+'/include',host+'/include/PR',host+'/src',host+'/assets',host+'/mods',
                  host+('/soh' if host=='soh' else '/2s2h'),'libultraship/include','libultraship/src','combo/menu']:
            flags+=['-I'+str(ROOT/p)]
        subprocess.run(['g++-14',*flags,'-I'+str(work),str(ROOT/'tests/zelda_run/native_test.cpp'),'-o',str(work/'test')],check=True)
        subprocess.run([str(work/'test')],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
        # The fixture declares the services it mocks. Compile the real bridge
        # too, where each project's native headers must supply those declarations.
        subprocess.run(['g++-14',*flags,'-I'+str(ROOT/'combo'),'-fsyntax-only',str(bridge)],check=True)
        print(f'PASS {host} production ZeldaRun translation unit',flush=True)
        skel = (ROOT/host/'src/code/z_skelanime.c').read_text()
        assert skel.count('LinkLocomotion_SelectSeasonalFrame(play, animation, frame, limbCount, frameTable)') == 1
        assert skel.count('LinkLocomotion_CopyArmedStride(play, original, frame, limbCount, frameTable)') == 1
        # Native paths choose private clips before changing the pose or calculating its frame range.
        player=re.sub(r'\s+', ' ', (ROOT/host/'src/overlays/actors/ovl_player_actor/z_player.c').read_text())
        run_sites=re.findall(r'ZeldaRun_Select\(\s*this,\s*LinkLocomotion_SelectPrivate\(', player)
        if host=='soh':
            assert len(run_sites)==2
            assert player.count('Player_GetWalkAnim(this)')==6
        else:
            assert len(run_sites)==1
            assert 'animation != original ? animation : LinkLocomotion_SelectPrivate(this, original, false)' in player
            assert 'animation != original ? animation : ZeldaRun_Select(this, LinkLocomotion_SelectPrivate(' in player

with tempfile.TemporaryDirectory(prefix='din-sword-') as tmp:
    binary = Path(tmp) / 'pose'
    subprocess.run(['gcc-14', '-std=c11', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-no-pie', str(ROOT / 'tests/din_presentation/pose_test.c'), '-lm', '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
