#!/usr/bin/env python3
"""Exercise the exact shared Hydro/Light/Spirit audio policy helpers with
instrumented sound requests, and check production native bank membership.

The fixtures use the real per-form input state machines and extract the small
native audio functions verbatim. No samples or actual engine mixer run here.
"""
from pathlib import Path
import os
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
forms = {}
for form, name in (("hydromancer", "Hydromancer"), ("luminary", "Luminary"), ("soulweaver", "Soulweaver")):
    forms[form] = (root / f"combo/gameplay/{form}/{name}Player.inc").read_text()

def definition(source, token):
    start = source.index(token)
    brace = source.index("{", start)
    depth = 0
    for i in range(brace, len(source)):
        if source[i] == "{": depth += 1
        elif source[i] == "}":
            depth -= 1
            if depth == 0: return source[start:i + 1]
    raise AssertionError(token)

ids = set(re.findall(r"\bNA_SE_\w+\b", "\n".join(forms.values())))
ids.update(("NA_SE_PL_WALK_WATER0", "NA_SE_PL_LAND_WATER0", "NA_SE_PL_JUMP_WATER0"))
bank_names = ("Player", "Item", "Env", "Enemy", "System", "Ocarina", "Voice")
params = (root / "soh/src/code/audio_sound_params.c").read_text()
banks = [(re.search(r"SoundParams s" + name + r"BankParams\[\]\s*=\s*\{(.*?)\};", params, flags=re.S).group(1)) for name in bank_names]
mm_bank_table = "\n".join(f.read_text() for f in (root / "mm/include/tables/sfx").glob("*.h"))
constants = {}
for host in ("soh", "mm"):
    defs = dict(re.findall(r"^#define (NA_SE_\w+)\s+(0x[0-9A-Fa-f]+)\b", (root / host / "include/sfx.h").read_text(), flags=re.M))
    for name in ids:
        value = int(defs[name], 16)
        assert value & 0x800, (host, name, "missing one-shot flag")
        if host == "soh":
            bank = banks[(value >> 12) & 7]
            assert (value & 0x7FF) < len(re.findall(r"\{[^{}]+\}", bank)), (name, value)
        else:
            match = re.search(r"/\*\s*(0x[\da-fA-F]+)\s*\*/\s*DEFINE_SFX\(" + name + r"\b", mm_bank_table)
            assert match and int(match.group(1), 16) == value, (host, name, value)
    constants[host] = "\n".join(f"#define {name} {defs[name]}" for name in sorted(ids))
    print(f"PASS {host}: {len(ids)} symbolic SFX IDs and native bank entries, including preserved shallow-water steps")

# Lifecycle and one-shot dispatch production wiring (audio-only additions).
hydro, lum, soul = (forms[name] for name in ("hydromancer", "luminary", "soulweaver"))
assert "NA_SE_PL_SWIM" not in definition(hydro, "static void HydroSpawn(")
assert "kind == HYDRO_BOLT" in definition(hydro, "static void HydroSpawn(")
assert "kind == HYDRO_WAVE" in definition(hydro, "static void HydroSpawn(")
for name in ("torrentLoop", "barrierLoop"):
    assert f"MedallionLoop_Stop(&sHydro.{name})" in definition(hydro, "static void HydroReset(")
    assert f"MedallionLoop_Stop(&sHydro.{name})" in definition(hydro, "static void HydroBeginInput(")
assert "HydroSustainAudio(play, p, castAllowed, b, previousBarrier);" in hydro
assert "MedallionLoop_Stop(&sLuminary.actionLoop)" in definition(lum, "static void LuminaryReset(")
assert "MedallionLoop_Stop(&sLuminary.actionLoop)" in definition(lum, "static void LuminaryBeginInput(")
assert "NA_SE_IT_MAGIC_ARROW_SHOT" in definition(lum, "static void LuminarySendAnchor(")
assert "NA_SE_IT_SHIELD_REFLECT_MG" in definition(lum, "static void LuminaryFire(")
assert "SoundSource_PlaySfxAtFixedWorldPos(play,&target" in definition(lum, "static void LuminaryFinishWarp(")
assert "LuminarySustainAudio(play,p,castAllowed,wasCharged);" in lum
for name in ("bodyLoop", "echoLoop"):
    assert f"MedallionLoop_Stop(&sSoulweaver.{name})" in definition(soul, "static void SoulweaverReset(")
assert "SoulweaverSustainAudio(play,p,castAllowed);" in soul
assert "SoulweaverEchoAudio(play,p,sSoulweaver.echo" in definition(soul, "static void SoulweaverBeginInput(")
assert "SoulweaverEchoAudio(play,p,target" in definition(soul, "static void SoulweaverBeginInput(")
assert "SoundSource_PlaySfxAtFixedWorldPos(play,&source" in definition(soul, "static void SoulweaverCommitSwap(")
assert "SoundSource_PlaySfxAtFixedWorldPos(play,&dest" in definition(soul, "static void SoulweaverCommitSwap(")

# The small native policy helpers execute against an instrumented mixer fixture,
# with separate stable voice positions and per-world-point one-shot history.
header = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "combo/gameplay/hydromancer/HydromancerActions.h"
#include "combo/gameplay/luminary/LuminaryActions.h"
#include "combo/gameplay/soulweaver/SoulweaverActions.h"
typedef uint8_t u8;
typedef uint16_t u16;
typedef int16_t s16;
typedef float f32;
typedef struct Vec3f { f32 x,y,z; } Vec3f;
typedef struct PlayState { int unused; } PlayState;
typedef struct Actor {
    struct { Vec3f pos; } world, focus;
    struct { struct { s16 y; } rot; } shape;
    int category;
} Actor;
typedef struct Player { Actor actor; Actor* focusActor; } Player;
enum { AC_HIT=4, ACTORCAT_ENEMY=5, ACTORCAT_BOSS=6, SOUL_BOLT_COUNT=2 };
typedef struct MedallionLoop { u16 active; Vec3f pos; int starts, stops, updates; } MedallionLoop;
typedef struct AudioEvent { Vec3f pos; u16 id; } AudioEvent;
static AudioEvent events[128];
static int eventCount;
static void emit(Vec3f* pos,u16 id) {
    assert(eventCount < 128);
    events[eventCount++] = (AudioEvent){*pos,id};
}
static void Player_PlaySfx(Player* p,u16 id) { emit(&p->actor.world.pos,id); }
static void SoundSource_PlaySfxAtFixedWorldPos(PlayState* play,Vec3f* pos,int ticks,u16 id) {
    (void)play; assert(ticks>=20 && ticks<=30); emit(pos,id);
}
static void MedallionLoop_Stop(MedallionLoop* loop) {
    if(loop->active) {loop->active=0;loop->stops++;}
}
static void MedallionLoop_Update(PlayState* play,MedallionLoop* loop,Vec3f* pos,u16 id,float volume) {
    (void)play; assert(volume > 0 && volume <= 1);
    if(loop->active!=id) {MedallionLoop_Stop(loop);loop->active=id;loop->starts++;}
    loop->updates++;loop->pos=*pos;
}
static float Player_GetHeight(Player* p) { (void)p; return 50; }
static float Math_SinS(s16 x) { return sinf(x*3.141592653589793f/32768); }
static float Math_CosS(s16 x) { return cosf(x*3.141592653589793f/32768); }
static struct {
    MedallionLoop torrentLoop, barrierLoop;
    u8 impactCooldown,visualBarrier;
    struct { struct { int acFlags; } base; } guard;
    HydroActions actions;
} sHydro;
static struct {
    MedallionLoop actionLoop;LuminaryActions actions;
    Vec3f dart,beamOrigin;
    int impactPlayed,dartTicks,lanceStopped;
} sLuminary;
typedef struct SoulweaverBolt {
    Vec3f pos,prev,direction;
    u8 life,registered,charged;
} SoulweaverBolt;
static struct {
    MedallionLoop bodyLoop,echoLoop;
    SoulweaverActions actions; SoulweaverBolt bolts[SOUL_BOLT_COUNT];
    Vec3f echo,swapOrigin,swapTarget;
    int echoManifested,echoValid,stationed;
} sSoulweaver;
static int SoulweaverActive(Player* p) { (void)p;return 1; }
static int validEchoCast=1;
static int SoulweaverValidate(PlayState* play, Player* p, Vec3f candidate, Vec3f* out, int exact, int strictRoom) {
    (void)play;(void)p;(void)exact;(void)strictRoom;*out=candidate;return validEchoCast;
}
'''
functions = "\n".join((
    definition(hydro,"static void HydroImpactAudio("),
    definition(hydro,"static void HydroSustainAudio("),
    definition(lum,"static Vec3f LuminaryAdd("),
    definition(lum,"static Vec3f LuminaryDelta("),
    definition(lum,"static f32 LuminaryLength("),
    definition(lum,"static Vec3f LuminaryNormalize("),
    definition(lum,"static void LuminaryLanceImpact("),
    definition(lum,"static void LuminarySustainAudio("),
    definition(soul,"static int SoulweaverBodyReady("),
    definition(soul,"static void SoulweaverFire("),
    definition(soul,"static void SoulweaverEchoAudio("),
    definition(soul,"static void SoulweaverSustainAudio("),
))
suite = r'''
static void hydroStep(PlayState* play, Player* p,int allowed,int fp,int b,int press,int r) {
    int previous=sHydro.visualBarrier;
    HydroActions_Tick(&sHydro.actions,allowed,fp,b,press,r);
    sHydro.visualBarrier=allowed&&!fp&&r&&!sHydro.actions.rBlocked&&!sHydro.actions.gathering;
    if(sHydro.impactCooldown)--sHydro.impactCooldown;
    HydroSustainAudio(play,p,allowed,b,previous);
}
static void testHydro(PlayState* play, Player* p) {
    HydroActions_Enter(&sHydro.actions);eventCount=0;
    for(int i=0;i<HYDRO_GATHER_TICKS;i++) hydroStep(play,p,1,0,0,0,0);
    for(int i=0;i<45;i++) hydroStep(play,p,1,0,1,i==0,0);
    assert(sHydro.torrentLoop.active==NA_SE_EV_WATER_WALL && sHydro.torrentLoop.starts==1);
    assert(sHydro.torrentLoop.updates>30 && eventCount==0); // no swim pellet spam
    hydroStep(play,p,1,0,0,0,0);assert(!sHydro.torrentLoop.active);
    hydroStep(play,p,1,0,0,0,1);
    assert(sHydro.barrierLoop.active==NA_SE_EV_WATER_CONVECTION);
    assert(eventCount==1 && events[0].id==NA_SE_EV_OUT_OF_WATER_L);
    for(int i=0;i<32;i++)hydroStep(play,p,1,0,0,0,1);
    assert(sHydro.barrierLoop.starts==1 && eventCount==1); // not per radial hit tick
    sHydro.guard.base.acFlags=AC_HIT;
    hydroStep(play,p,1,0,0,0,1);
    assert(eventCount==2 && events[1].id==NA_SE_EV_DIVE_INTO_WATER);
    sHydro.guard.base.acFlags=0;
    for(int i=0;i<8;i++)HydroImpactAudio(play,(Vec3f){100,0,0},NA_SE_EV_WATERDROP);
    assert(eventCount==2); // same-frame multi-pellet burst is suppressed
    for(int i=0;i<5;i++)hydroStep(play,p,1,0,0,0,1);
    HydroImpactAudio(play,(Vec3f){100,0,0},NA_SE_EV_WATERDROP);
    assert(eventCount==3 && events[2].pos.x==100);
    hydroStep(play,p,1,0,0,0,0);
    assert(!sHydro.barrierLoop.active && events[3].id==NA_SE_EV_OUT_OF_WATER);
    hydroStep(play,p,1,1,0,0,1);assert(!sHydro.barrierLoop.active);
    for(int i=0;i<20;i++)hydroStep(play,p,1,1,1,i==0,1);
    assert(sHydro.torrentLoop.active==NA_SE_EV_WATER_WALL);
    hydroStep(play,p,0,1,1,0,1);assert(!sHydro.torrentLoop.active);
}
static unsigned lightStep(PlayState* play,Player* p,int allowed,int fp,int b,int bp,int r,int rp) {
    int wasCharged=sLuminary.actions.phase==LUMINARY_CHARGED;
    unsigned event=LuminaryActions_Tick(&sLuminary.actions,allowed,fp,b,bp,r,rp);
    if(event==LUMINARY_FIRE) sLuminary.lanceStopped=0;
    if(event==LUMINARY_SEND_ANCHOR) sLuminary.dartTicks=10;
    LuminarySustainAudio(play,p,allowed,wasCharged);
    return event;
}
static void testLight(PlayState* play,Player* p) {
    eventCount=0;LuminaryActions_Enter(&sLuminary.actions);
    for(int i=0;i<LUMINARY_ACTIVATE_TICKS;i++) lightStep(play,p,1,0,0,0,0,0);
    lightStep(play,p,1,0,1,1,0,0);
    assert(sLuminary.actionLoop.active==NA_SE_EV_LIGHT_GATHER);
    lightStep(play,p,1,0,0,0,0,0);
    assert(!sLuminary.actionLoop.active && eventCount==0);
    for(int i=0;i<LUMINARY_CHARGE_TICKS+15;i++)lightStep(play,p,1,0,1,i==0,0,0);
    assert(sLuminary.actionLoop.active==NA_SE_PL_ARROW_CHARGE_LIGHT);
    assert(eventCount==1 && events[0].id==NA_SE_SY_SET_LIGHT_ARROW);
    assert(lightStep(play,p,1,0,0,0,0,0)==LUMINARY_FIRE);
    assert(sLuminary.actionLoop.active==NA_SE_IT_SHIELD_BEAM);
    for(int i=0;i<2;i++)LuminaryLanceImpact(play,(Vec3f){140,10,2});
    assert(eventCount==2 && events[1].id==NA_SE_IT_EXPLOSION_LIGHT && events[1].pos.x==140);
    lightStep(play,p,0,0,0,0,0,0);
    assert(!sLuminary.actionLoop.active);
    lightStep(play,p,1,0,0,0,1,1);
    sLuminary.dart=(Vec3f){72,18,4};
    assert(lightStep(play,p,1,0,0,0,0,0)==LUMINARY_SEND_ANCHOR);
    assert(sLuminary.actionLoop.active==NA_SE_EV_GOD_LIGHTBALL_2 && sLuminary.actionLoop.pos.x==72);
    sLuminary.dart.x=110;
    lightStep(play,p,1,0,0,0,0,0);assert(sLuminary.actionLoop.pos.x==110);
    lightStep(play,p,1,1,0,0,0,0);assert(!sLuminary.actionLoop.active);
}
static void testSoul(PlayState* play,Player* p) {
    eventCount=0;sSoulweaver.echo=(Vec3f){125,0,0};
    sSoulweaver.echoValid=1;sSoulweaver.stationed=1;
    SoulweaverActions_Enter(&sSoulweaver.actions);
    for(int i=0;i<SOUL_ACTIVATE_TICKS;i++){
        SoulweaverActions_Tick(&sSoulweaver.actions,1,0,0,0,0,0,0,1);
        SoulweaverSustainAudio(play,p,1);
    }
    assert(eventCount==1 && events[0].pos.x==125); // manifestation just once
    for(int i=0;i<SOUL_CHARGE_TICKS+5;i++){
        SoulweaverActions_Tick(&sSoulweaver.actions,1,1,i==0,0,0,0,0,1);
        SoulweaverSustainAudio(play,p,1);
    }
    assert(sSoulweaver.bodyLoop.active==NA_SE_PL_MAGIC_SOUL_FLASH);
    assert(sSoulweaver.echoLoop.active==NA_SE_PL_MAGIC_SOUL_FLASH && sSoulweaver.echoLoop.pos.x==125);
    assert(eventCount==1); // held charge never retriggers one shot
    assert(SoulweaverActions_Tick(&sSoulweaver.actions,1,0,0,1,0,0,0,1)==SOUL_FIRE_CHARGED);
    SoulweaverFire(play,p,1);SoulweaverSustainAudio(play,p,1);
    assert(!sSoulweaver.bodyLoop.active && !sSoulweaver.echoLoop.active);
    assert(eventCount==3 && events[1].pos.x==p->actor.world.pos.x && events[2].pos.x==125);
    assert(events[1].id==NA_SE_PL_MAGIC_SOUL_FLASH && events[2].id==NA_SE_PL_MAGIC_SOUL_FLASH);
    SoulweaverFire(play,p,0);assert(eventCount==3); // both occupied
    memset(sSoulweaver.bolts,0,sizeof(sSoulweaver.bolts));validEchoCast=0;
    SoulweaverFire(play,p,0);assert(eventCount==4 && events[3].id==NA_SE_PL_MAGIC_SOUL_BALL); // invalid echo silent
    memset(sSoulweaver.bolts,0,sizeof(sSoulweaver.bolts));validEchoCast=1;sSoulweaver.echoValid=0;
    SoulweaverFire(play,p,0);assert(eventCount==5); // invisible echo silent
    sSoulweaver.echoValid=1;
    sSoulweaver.swapOrigin=(Vec3f){0,0,0};sSoulweaver.swapTarget=(Vec3f){100,0,0};
    sSoulweaver.actions.phase=SOUL_SWAP;sSoulweaver.actions.ticks=5;
    SoulweaverSustainAudio(play,p,1);
    assert(sSoulweaver.bodyLoop.active==NA_SE_EV_LINK_WARP_OUT && sSoulweaver.echoLoop.active==NA_SE_EV_LINK_WARP_OUT);
    assert(fabsf(sSoulweaver.bodyLoop.pos.x-30)<0.01f && fabsf(sSoulweaver.echoLoop.pos.x-70)<0.01f);
    SoulweaverSustainAudio(play,p,0);assert(!sSoulweaver.bodyLoop.active && !sSoulweaver.echoLoop.active);
    SoulweaverEchoAudio(play,p,sSoulweaver.echo,NA_SE_OC_SECRET_WARP_OUT);
    assert(events[eventCount-1].pos.x==125);
}
int main(void) {
    PlayState play={0}; Player p={0}; p.actor.world.pos.x=20;
    testHydro(&play,&p);testLight(&play,&p);testSoul(&play,&p);
    puts("PASS production audio policy sequences, impact cooldown, charge/cancel/flight, valid spatial echo origins and wisp movement");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    for host in ("soh", "mm"):
        src = Path(td) / f"{host}.c"
        binary = Path(td) / host
        src.write_text(constants[host] + "\n" + header + functions + suite)
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-I" + str(root), str(src), "-lm", "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
