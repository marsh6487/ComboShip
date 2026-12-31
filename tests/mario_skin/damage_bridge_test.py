#!/usr/bin/env python3
"""Exercise the two actual host intercept functions with a libsm64 damage recorder."""
from pathlib import Path
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
for host in ('soh/expansions/sm64', 'mm/2s2h/expansions/sm64'):
    source = (ROOT / host / 'sm64_mario.c').read_text()
    match = re.search(r'^void Sm64Mario_InterceptDamage\(.*?^}', source, re.M | re.S)
    assert match
    oot = host.startswith('soh')
    code = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef int32_t s32;
typedef int16_t s16;
typedef struct Vec3f {float x,y,z;} Vec3f;
typedef struct Actor {
    struct {unsigned char damage, damageEffect, acHitEffect;} colChkInfo;
    struct {Vec3f pos;} world;
    struct Actor* parent;
    float speedXZ, speed; Vec3f velocity;
} Actor;
typedef struct {
    Actor actor;
    struct {struct {unsigned acFlags; Actor* ac;} base;
            struct {int radius,height;} dim;} cylinder;
    int invincibilityTimer; unsigned stateFlags1;
    u8 knockbackType, knockbackDamage, unk_B75, unk_B74, bodyIsBurning;
} Player;
typedef struct {struct {int state;} csCtx;} PlayState;
struct {int health; struct {struct {struct {int health;} playerData;} saveInfo;} save;} gSaveContext;
#define AC_HIT 2
#define SM64_WORLD_SCALE 4.f
#define SM64_MARIO_METAL_CAP 4
#define SM64_ACT_FLAG_AIR 0x800
#define SM64_ACT_SHIVERING 7
#define SM64_ACT_SHOCKED 8
#define lusprintf(...) ((void)0)
static struct {unsigned flags, action;} sSm64OutState;
static Actor* sSm64HeldActor;
static int sSm64MarioId=1, ready=1, hits, reactions;
static s16 sMarioHurtCooldown;
static int Sm64Mario_IsReady(void){return ready;}
static void damage(int id, u32 amount, u32 type, float x,float y,float z){
    assert(id==1 && amount==1); ++hits;
}
static void reaction(int id,u32 action) { ++reactions; }
static void (*p_sm64_mario_take_damage)(int,u32,u32,float,float,float)=damage;
static void (*p_sm64_set_mario_action)(int,u32)=reaction;
''' + match[0] + r'''
int main(void) {
    Player p={0}; PlayState play={0};
    p.cylinder.base.acFlags=AC_HIT; p.actor.colChkInfo.damage=3;
    p.actor.colChkInfo.acHitEffect=1; p.bodyIsBurning=1;
    Sm64Mario_InterceptDamage(&play,&p);
    assert(hits==1 && reactions==0 && !p.bodyIsBurning && !p.actor.colChkInfo.damage &&
           !p.actor.colChkInfo.acHitEffect && !(p.cylinder.base.acFlags & AC_HIT));
    for (int i=0;i<39;++i) {
        p.cylinder.base.acFlags=AC_HIT; p.actor.colChkInfo.acHitEffect=1;
        Sm64Mario_InterceptDamage(&play,&p);
    }
    assert(hits==1 && reactions==0);
    p.KNOCK=2; p.DAMAGE=3; p.bodyIsBurning=1;
    Sm64Mario_InterceptDamage(&play,&p);
    assert(hits==2 && !p.KNOCK && !p.DAMAGE && !p.bodyIsBurning);
    sMarioHurtCooldown=0; p.KNOCK=2; p.DAMAGE=0;
    Sm64Mario_InterceptDamage(&play,&p);
    assert(hits==2 && !p.KNOCK);
    sSm64OutState.flags=SM64_MARIO_METAL_CAP;
    p.KNOCK=2; p.DAMAGE=5; p.bodyIsBurning=1;
    Sm64Mario_InterceptDamage(&play,&p);
    assert(hits==2 && !p.KNOCK && !p.bodyIsBurning);
    ready=0; p.KNOCK=2; p.bodyIsBurning=1;
    Sm64Mario_InterceptDamage(&play,&p);
    assert(p.KNOCK==2 && p.bodyIsBurning);
}
'''
    code = code.replace('.KNOCK', '.knockbackType' if oot else '.unk_B75').replace('.DAMAGE', '.knockbackDamage' if oot else '.unk_B74')
    with tempfile.TemporaryDirectory() as tmp:
        c = Path(tmp) / 'test.c'
        c.write_text(code)
        binary = Path(tmp) / 'test'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', '-fno-pie', '-no-pie', str(c), '-o', str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
    print(f'PASS {host}: fire impact, repeated contact, direct knockback, metal immunity, inactive form')
