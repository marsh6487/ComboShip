#!/usr/bin/env python3
"""Verify native bank identities and exercise the production phase/audio selectors
for the three fire/wind/shadow forms against deterministic recording sinks.

This intentionally substitutes only the sink and minimal player position shim;
it does not claim actual game audio playback or native sound mixer coverage.
"""
from pathlib import Path
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sources = {
    form: (ROOT / "combo/gameplay" / form.lower() / f"{form}Player.inc").read_text()
    for form in ("Zephyr", "Nightstalker", "Pyreborn")
}


def function(source, signature):
    begin = source.index(signature)
    brace = source.index("{", begin)
    depth = 1
    for i in range(brace + 1, len(source)):
        depth += (source[i] == "{") - (source[i] == "}")
        if depth == 0:
            return source[begin:i + 1]
    raise AssertionError(signature)


def ordered(source, *tokens):
    positions = [source.index(t) for t in tokens]
    assert positions == sorted(positions), tokens


zephyr, night, pyre = (sources[f] for f in ("Zephyr", "Nightstalker", "Pyreborn"))
for form, source in sources.items():
    # Colliders are reset every update. Audio cancellation must not be wired
    # into that recurring reset, or the loop audibly retriggers each tick.
    assert "MedallionLoop" not in function(source, f"static void {form}StopStrikes")
    update_call = f"{form}UpdateAudio(play,p," if form != "Pyreborn" else "PyrebornUpdateAudio(play,p);"
    assert source.count(update_call) == 1
    assert source.count("ItemMagic_Consume(") == 1

assert "MedallionLoop_Stop(&sZephyr.glideSound)" in function(zephyr, "static void ZephyrReset")
assert "MedallionLoop_Stop(&sZephyr.vortexSound)" in function(zephyr, "static void ZephyrReset")
assert "MedallionLoop_Stop(&sZephyr.glideSound)" in function(zephyr, "static f32 ZephyrBeforeMove")
zinput = function(zephyr, "static void ZephyrBeginInput")
ordered(zinput, "ZephyrActions_Tick", "ZephyrMakeVortex(play,p)", "if(!sZephyr.vortexValid)",
        "else SoundSource_PlaySfxAtFixedWorldPos(play,&sZephyr.vortex", "ZephyrVortex(play,p)",
        "ZephyrUpdateAudio(play,p,castAllowed,aerial)")
assert "NA_SE_PL_MAGIC_WIND" not in night
assert "MedallionLoop_Stop(&sNightstalker.veilSound)" in function(night, "static void NightstalkerCancel")
assert "NightstalkerCancel();" in function(night, "static void NightstalkerReset")
ordered(function(night, "static int NightstalkerLandAmbush"), "NightstalkerAmbushPoint(play,p,a,&target)",
        "p->actor.world.pos=p->actor.prevPos=target", "SoundSource_PlaySfxAtFixedWorldPos(play,&target")
ordered(function(night, "static void NightstalkerBeginInput"), "int wasProtected=NightstalkerVeilProtects",
        "sNightstalker.veilHeld=", "NightstalkerActions_Tick", "if(!sNightstalker.canAct){NightstalkerCancel();return;}",
        "NightstalkerUpdateAudio(play,p,wasProtected)")
assert "MedallionLoop_Stop(&sPyreborn.chargeSound)" in function(pyre, "static void PyrebornClearFire")
assert "MedallionLoop_Stop(&sPyreborn.fireSound)" in function(pyre, "static void PyrebornClearFire")
assert "PyrebornClearFire();" in function(pyre, "static void PyrebornCancel")
assert "PyrebornCancel();" in function(pyre, "static void PyrebornReset")
pinput = function(pyre, "static void PyrebornBeginInput")
ordered(pinput, "PyrebornAgeFire();", "PyrebornActions_Tick", "if(!sPyreborn.canAct){PyrebornCancel();return;}",
        "event==PYREBORN_ERUPTION_STRIKE", "if(!PyrebornPlacePoint(play,p,spot", "sPyreborn.eruptionLife=23;",
        "SoundSource_PlaySfxAtFixedWorldPos(play,&sPyreborn.eruption")
ordered(pinput, "event==PYREBORN_WALL_PLACE", "if(valid){", "sPyreborn.wall[i]=(PyrebornFire)",
        "SoundSource_PlaySfxAtFixedWorldPos(play,&verified[PYREBORN_WALL_MAX/2]", "PyrebornSampleTrail(play,p)",
        "PyrebornUpdateAudio(play,p);")
assert pinput.count("SoundSource_PlaySfxAtFixedWorldPos") == 2
assert "MedallionLoop" not in function(pyre, "static void PyrebornDamage")

# Both banks have real ID entries, not merely symbolic declarations.
all_ids = set(re.findall(r"\bNA_SE_[A-Z0-9_]+\b", "\n".join(sources.values())))
ma = (ROOT / "soh/src/code/audio_sound_params.c").read_text()
mm_table = "\n".join(t.read_text() for t in (ROOT / "mm/include/tables/sfx").glob("*_table.h"))
banks = {0: "Player", 1: "Item", 2: "Env", 3: "Enemy", 4: "System", 5: "Ocarina", 6: "Voice"}
bank_sizes = {idx: len(re.findall(r"\{[^{}]*\}", re.search(rf"SoundParams s{name}BankParams\[\]\s*=\s*\{{(.*?)\}};", ma, re.S)[1]))
              for idx, name in banks.items()}

harness = r"""
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "combo/gameplay/zephyr/ZephyrActions.h"
#include "combo/gameplay/nightstalker/NightstalkerActions.h"
#include "combo/gameplay/pyreborn/PyrebornActions.h"
typedef float f32;
typedef unsigned char u8;
typedef struct {float x,y,z;} Vec3f;
typedef struct {int unused;} PlayState;
typedef struct {struct {struct {Vec3f pos;} world;} actor;} Player;
typedef struct {Vec3f pos;u8 life;} PyrebornFire;
typedef struct {int active, starts, stops, refreshes; unsigned id; Vec3f pos; float volume;} MedallionLoop;
static void MedallionLoop_Update(PlayState* play,MedallionLoop* loop,Vec3f* pos,unsigned id,float volume) {
    (void)play;
    assert(volume>0 && volume<=1);
    if (!loop->active || loop->id!=id) ++loop->starts;
    loop->active=1; loop->id=id; loop->pos=*pos; loop->volume=volume; ++loop->refreshes;
}
static void MedallionLoop_Stop(MedallionLoop* loop) {
    if(loop->active) ++loop->stops;
    loop->active=0;
}
static unsigned cue;static int cueCount;
static void Player_PlaySfx(Player* p,unsigned id){(void)p;cue=id;++cueCount;}
static float Player_GetHeight(Player* p){(void)p;return 60.0f;}
static struct {ZephyrActions actions; MedallionLoop glideSound,vortexSound; Vec3f vortex; int vortexValid;} sZephyr;
static struct {NightstalkerActions actions; MedallionLoop veilSound; int veilHeld;} sNightstalker;
static struct {PyrebornActions actions; MedallionLoop chargeSound,fireSound;
    PyrebornFire trail[PYREBORN_CINDER_MAX],wall[PYREBORN_WALL_MAX];
    Vec3f eruption; int wallValid,eruptionPreviewValid,eruptionLife;} sPyreborn;
"""

luminary = (ROOT / "combo/gameplay/luminary/LuminaryPlayer.inc").read_text()
functions = [function(luminary, "static f32 LuminarySmooth"), function(luminary, "static Vec3f LuminaryDelta")]
functions += [function(sources[f], f"static void {f}UpdateAudio") for f in sources]
main = r"""
int main(void){
    PlayState play={0};Player p={0};
    // One continuous airflow source through dash-to-glide, valid aerial only.
    sZephyr.actions.phase=ZEPHYR_DASH;sZephyr.actions.ticks=ZEPHYR_DASH_TICKS-1;
    ZephyrUpdateAudio(&play,&p,1,1);
    ZephyrActions_Tick(&sZephyr.actions,1,0,1,0,0,0,0,1,0,0,0);
    assert(sZephyr.actions.phase==ZEPHYR_GLIDE);
    for(int i=0;i<9;++i)ZephyrUpdateAudio(&play,&p,1,1);
    assert(sZephyr.glideSound.starts==1&&sZephyr.glideSound.stops==0&&sZephyr.glideSound.refreshes==10);
    assert(sZephyr.glideSound.id==NA_SE_EV_FLYING_AIR);
    ZephyrUpdateAudio(&play,&p,0,1);
    assert(!sZephyr.glideSound.active&&sZephyr.glideSound.stops==1);
    sZephyr.actions.phase=ZEPHYR_VORTEX;sZephyr.vortex=(Vec3f){77,12,-8};
    ZephyrUpdateAudio(&play,&p,1,0);assert(!sZephyr.vortexSound.active); // failed placement
    sZephyr.vortexValid=1;ZephyrUpdateAudio(&play,&p,1,0);ZephyrUpdateAudio(&play,&p,1,0);
    assert(sZephyr.vortexSound.starts==1&&sZephyr.vortexSound.pos.x==77&&sZephyr.vortexSound.id==NA_SE_EV_WIND_TRAP);
    sZephyr.vortexValid=0;ZephyrUpdateAudio(&play,&p,1,0);assert(!sZephyr.vortexSound.active);

    // Veil has no resonance outside its actual held protection window.
    sNightstalker.actions.phase=NIGHTSTALKER_VEIL;sNightstalker.actions.ticks=NIGHTSTALKER_VEIL_BEGIN-1;
    sNightstalker.veilHeld=1;NightstalkerUpdateAudio(&play,&p,0);assert(!sNightstalker.veilSound.active);
    sNightstalker.actions.ticks=NIGHTSTALKER_VEIL_BEGIN;
    for(int i=0;i<4;++i)NightstalkerUpdateAudio(&play,&p,i!=0);
    assert(sNightstalker.veilSound.starts==1&&sNightstalker.veilSound.id==NA_SE_EV_FANTOM_WARP_L2&&cueCount==0);
    sNightstalker.veilHeld=0;NightstalkerUpdateAudio(&play,&p,1);NightstalkerUpdateAudio(&play,&p,0);
    assert(sNightstalker.veilSound.stops==1&&cueCount==1&&cue==NA_SE_EN_PO_DISAPPEAR);
    sNightstalker.actions.ticks=NIGHTSTALKER_VEIL_END;sNightstalker.veilHeld=1;
    NightstalkerUpdateAudio(&play,&p,0);assert(!sNightstalker.veilSound.active&&cueCount==1);

    // Valid charge preview can have charge audio but never world fire crackle.
    sPyreborn.actions.phase=PYREBORN_B_PENDING;sPyreborn.actions.ticks=PYREBORN_CHARGE_START;
    PyrebornUpdateAudio(&play,&p);assert(!sPyreborn.fireSound.active&&!sPyreborn.chargeSound.active);
    sPyreborn.eruptionPreviewValid=1;PyrebornUpdateAudio(&play,&p);PyrebornUpdateAudio(&play,&p);
    assert(sPyreborn.chargeSound.id==NA_SE_PL_ARROW_CHARGE_FIRE&&sPyreborn.chargeSound.starts==1&&!sPyreborn.fireSound.active);
    sPyreborn.actions.phase=PYREBORN_ERUPTION;
    sPyreborn.trail[0]=(PyrebornFire){{12,0,0},50};
    sPyreborn.wall[0]=(PyrebornFire){{5,0,0},50};
    sPyreborn.trail[1]=(PyrebornFire){{1,0,0},0}; // expired nearest point ignored
    PyrebornUpdateAudio(&play,&p);
    assert(!sPyreborn.chargeSound.active&&sPyreborn.chargeSound.stops==1);
    assert(sPyreborn.fireSound.id==NA_SE_EV_TORCH&&sPyreborn.fireSound.pos.x==5&&sPyreborn.fireSound.starts==1);
    p.actor.world.pos.x=13;
    PyrebornUpdateAudio(&play,&p);assert(sPyreborn.fireSound.pos.x==12&&sPyreborn.fireSound.starts==1);
    sPyreborn.eruption=(Vec3f){13,0,1};sPyreborn.eruptionLife=12;
    sPyreborn.trail[0].life=0;sPyreborn.wall[0].life=0;
    PyrebornUpdateAudio(&play,&p);
    assert(sPyreborn.fireSound.pos.x==13&&sPyreborn.fireSound.pos.z==1&&sPyreborn.fireSound.starts==1);
    float volume=sPyreborn.fireSound.volume;sPyreborn.eruptionLife=1;PyrebornUpdateAudio(&play,&p);
    assert(sPyreborn.fireSound.volume<volume&&sPyreborn.fireSound.starts==1);
    sPyreborn.eruptionLife=PyrebornFireAge(sPyreborn.eruptionLife);PyrebornUpdateAudio(&play,&p);
    assert(!sPyreborn.fireSound.active&&sPyreborn.fireSound.stops==1);
    puts("PASS: Zephyr dash/glide continuity, vortex placement/expiry; held Veil sustain/fade; live nearest Pyreborn fire, charge gate, no per-node retrigger");
}
"""

for host in ("soh", "mm"):
    raw = (ROOT / host / "include/sfx.h").read_text()
    found = dict(re.findall(r"^#define\s+(NA_SE_[A-Z0-9_]+)\s+(0x[0-9A-Fa-f]+)", raw, re.M))
    for identifier in all_ids:
        assert identifier in found, (host, identifier)
        val = int(found[identifier], 16)
        if host == "soh":
            assert (val >> 12) in bank_sizes and (val & 0xfff) - 0x800 < bank_sizes[val >> 12] and (val & 0xfff) >= 0x800, identifier
        else:
            assert re.search(r"DEFINE_SFX\(" + identifier + r"\s*,", mm_table), identifier
    with tempfile.TemporaryDirectory() as directory:
        cfile = Path(directory) / "audio.c"
        exe = Path(directory) / "audio"
        defines = "\n".join(f"#define {name} {found[name]}" for name in sorted(all_ids))
        cfile.write_text(defines + "\n" + harness + "\n" + "\n".join(functions) + "\n" + main)
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-I" + str(ROOT), str(cfile), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    print(f"PASS {host}: {len(all_ids)} actual bank IDs; native selector contracts (recording sink only)")
