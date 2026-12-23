#include <assert.h>
#include <stdio.h>
#include <limits.h>
#include "combo/gameplay/zephyr/ZephyrActions.h"
#define T(allowed,g,aero,v,r,rp,rr,gl,b,bp,br) ZephyrActions_Tick(&a,allowed,g,aero,v,r,rp,rr,gl,b,bp,br)
int main(void){
    ZephyrActions a;
    ZephyrActions_Enter(&a,1);
    for(int i=0;i<ZEPHYR_ACTIVATE_TICKS;++i)
        assert(T(1,1,0,1,1,i==0,0,0,0,0,0)==ZEPHYR_NONE);
    assert(a.phase==ZEPHYR_IDLE);
    assert(T(1,1,0,1,1,1,0,0,0,0,0)==ZEPHYR_NONE && a.phase==ZEPHYR_VAULT_GATHER);
    assert(T(1,1,0,1,0,0,1,0,0,0,0)==ZEPHYR_NONE && a.phase==ZEPHYR_IDLE);
    for(int i=0;i<ZEPHYR_VAULT_HOLD_TICKS;++i)
        assert(T(1,1,0,1,1,i==0,0,0,0,0,0)==ZEPHYR_NONE);
    assert(T(1,1,0,1,0,0,1,0,0,0,0)==ZEPHYR_VAULT_EVENT);
    assert(T(1,0,1,0,1,1,0,0,0,0,0)==ZEPHYR_DASH_EVENT && a.dashSpent);
    for(int i=0;i<ZEPHYR_DASH_TICKS;++i)
        assert(T(1,0,1,0,1,i==0,0,1,0,0,0)==ZEPHYR_NONE);
    assert(a.phase==ZEPHYR_GLIDE);
    assert(T(1,0,1,0,1,1,0,1,0,0,0)==ZEPHYR_NONE && a.dashSpent);
    assert(T(0,0,1,0,0,0,0,0,0,0,0)==ZEPHYR_NONE && a.dashSpent && a.phase==ZEPHYR_IDLE);
    assert(T(1,0,1,0,1,1,0,0,0,0,0)==ZEPHYR_NONE);
    assert(T(1,1,0,1,0,0,0,0,0,0,0)==ZEPHYR_NONE && !a.dashSpent);
    assert(T(1,0,1,0,1,1,0,0,0,0,0)==ZEPHYR_DASH_EVENT);
    ZephyrActions_Enter(&a,0);
    for(int i=0;i<ZEPHYR_ACTIVATE_TICKS;++i)assert(T(1,0,1,0,0,0,0,0,0,0,0)==ZEPHYR_NONE);
    assert(T(1,0,1,0,1,1,0,1,0,0,0)==ZEPHYR_NONE && a.dashSpent);
    assert(T(1,1,0,1,0,0,0,0,1,1,0)==ZEPHYR_NONE && a.phase==ZEPHYR_ATTACK_CHARGE);
    assert(T(1,1,0,1,0,0,0,0,0,0,1)==ZEPHYR_SWEEP_EVENT);
    for(int i=0;i<ZEPHYR_ATTACK_RECOVERY;++i)assert(T(1,1,0,1,0,0,0,0,0,0,0)==ZEPHYR_NONE);
    for(int i=0;i<ZEPHYR_VORTEX_CHARGE_TICKS;++i)
        assert(T(1,1,0,1,0,0,0,0,1,i==0,0)==ZEPHYR_NONE);
    for(int i=0;i<100000;++i)assert(T(1,1,0,1,0,0,0,0,1,0,0)==ZEPHYR_NONE);
    assert(a.ticks==ZEPHYR_VORTEX_CHARGE_TICKS);
    assert(T(1,1,0,1,0,0,0,0,0,0,1)==ZEPHYR_VORTEX_EVENT);
    for(int i=0;i<ZEPHYR_VORTEX_TICKS;++i)
        assert(T(1,1,0,1,0,0,0,0,0,0,0)==ZEPHYR_NONE);
    assert(a.phase==ZEPHYR_RECOVERY);
    ZephyrActions_Cancel(&a);
    assert(T(1,1,0,1,0,0,0,0,1,1,0)==ZEPHYR_NONE);
    assert(T(1,1,0,1,0,0,0,0,0,0,0)==ZEPHYR_NONE && a.phase==ZEPHYR_IDLE);
    assert(ZephyrEnemyAllowed(1,1,1,1,1,0,1,1,0));
    for(int i=0;i<9;++i){
        int v[9]={1,1,1,1,1,0,1,1,0};v[i]=!v[i];
        assert(!ZephyrEnemyAllowed(v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8]));
    }
    assert(ZephyrStrikeFrameAllowed(99,100));
    assert(!ZephyrStrikeFrameAllowed(99,99));
    assert(!ZephyrStrikeFrameAllowed(99,101));
    assert(!ZephyrStrikeFrameAllowed(99,98));
    assert(ZephyrStrikeFrameAllowed(UINT_MAX,0));
    assert(ZephyrStrikeTargetAllowed(1,1,1,1,1,1));
    for(int i=0;i<6;++i){int v[6]={1,1,1,1,1,1};v[i]=0;assert(!ZephyrStrikeTargetAllowed(v[0],v[1],v[2],v[3],v[4],v[5]));}
    puts("PASS: Zephyr bounded charge, real release, vault, one directional air dash per airtime, glide, vortex/recovery, interrupted input and intended-enemy policy");
}
