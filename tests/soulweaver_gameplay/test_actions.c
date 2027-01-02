#include <assert.h>
#include <stdio.h>
#include "combo/gameplay/soulweaver/SoulweaverActions.h"
#define T(allowed,b,bp,br,r,rp,rr,stationed) SoulweaverActions_Tick(&a,allowed,b,bp,br,r,rp,rr,stationed)
int main(void) {
    SoulweaverActions a;
    SoulweaverActions_Enter(&a);
    for(int i=0;i<SOUL_ACTIVATE_TICKS;++i) assert(T(1,1,i==0,0,0,0,0,0)==SOUL_NO_EVENT);
    assert(a.phase==SOUL_IDLE && !a.ticks);
    assert(T(1,1,0,0,0,0,0,0)==SOUL_NO_EVENT && a.phase==SOUL_IDLE);
    assert(T(1,1,1,0,0,0,0,0)==SOUL_NO_EVENT && a.phase==SOUL_CHARGE);
    assert(T(1,0,0,1,0,0,0,0)==SOUL_FIRE && a.phase==SOUL_RECOVER && a.alternateHand==1);
    for(int i=0;i<SOUL_RECOVERY_TICKS;++i) assert(T(1,1,i==0,0,0,0,0,0)==SOUL_NO_EVENT);
    assert(a.phase==SOUL_IDLE);
    for(int i=0;i<SOUL_CHARGE_TICKS;++i) assert(T(1,1,i==0,0,0,0,0,0)==SOUL_NO_EVENT);
    for(int i=0;i<100000;++i) assert(T(1,1,0,0,0,0,0,0)==SOUL_NO_EVENT);
    assert(a.ticks==SOUL_CHARGE_TICKS);
    assert(T(1,0,0,1,0,0,0,0)==SOUL_FIRE_CHARGED && a.alternateHand==0);
    SoulweaverActions_Cancel(&a);
    assert(T(1,1,1,0,0,0,0,0)==SOUL_NO_EVENT);
    assert(T(1,0,0,0,0,0,0,0)==SOUL_NO_EVENT && a.phase==SOUL_IDLE);
    assert(T(1,0,0,0,1,1,0,0)==SOUL_NO_EVENT && a.phase==SOUL_AIM);
    assert(T(1,0,0,0,0,0,1,0)==SOUL_RECALL && a.phase==SOUL_IDLE);
    for(int i=0;i<SOUL_PLACE_HOLD_TICKS;++i) assert(T(1,0,0,0,1,i==0,0,0)==SOUL_NO_EVENT);
    assert(T(1,0,0,0,0,0,1,0)==SOUL_PLACE);
    assert(T(1,0,0,0,1,1,0,0)==SOUL_NO_EVENT);
    assert(T(1,1,1,0,1,0,0,0)==SOUL_NO_EVENT && a.phase==SOUL_AIM);
    assert(T(1,0,0,0,0,0,0,0)==SOUL_NO_EVENT && a.phase==SOUL_IDLE);
    assert(T(1,1,1,0,1,1,0,1)==SOUL_START_SWAP && a.phase==SOUL_SWAP);
    for(int i=1;i<=SOUL_SWAP_TICKS;++i) {
        unsigned event=T(1,0,0,0,0,0,0,1);
        assert(event==(i==SOUL_SWAP_MIDPOINT?SOUL_COMMIT_SWAP:SOUL_NO_EVENT));
    }
    assert(a.phase==SOUL_RECOVER);
    SoulweaverActions_Cancel(&a);
    assert(T(1,1,1,0,1,1,0,1)==SOUL_START_SWAP);
    assert(T(0,0,0,0,0,0,0,1)==SOUL_NO_EVENT && a.phase==SOUL_IDLE);
    assert(T(1,0,0,0,0,0,0,1)==SOUL_NO_EVENT);
    assert(SoulweaverCanSwap(1,1,1,1,1,1));
    for(int i=0;i<6;++i){int v[6]={1,1,1,1,1,1};v[i]=0;assert(!SoulweaverCanSwap(v[0],v[1],v[2],v[3],v[4],v[5]));}
    puts("PASS: Soulweaver entry, tap/charged strikes, bounded hold, R tap/place, swap midpoint and interruption, fail-closed swap");
}
