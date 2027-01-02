#include <assert.h>
#include <stdio.h>
#include "combo/gameplay/pyreborn/PyrebornActions.h"
#define T(a,b,bp,br,r,rp,rr) PyrebornActions_Tick(&(a),1,b,bp,br,r,rp,rr)
static void idle(PyrebornActions* a,int n){
    while(n--)assert(T(*a,0,0,0,0,0,0)==PYREBORN_NONE);
}
int main(void){
    assert(PYREBORN_ENTRY_COST==4);
    PyrebornActions a={0};
    PyrebornActions_Enter(&a);idle(&a,PYREBORN_ACTIVATE_TICKS);assert(a.phase==PYREBORN_IDLE);
    assert(T(a,1,1,0,0,0,0)==PYREBORN_NONE);
    assert(T(a,0,0,1,0,0,0)==PYREBORN_LASH_START);
    for(int i=1;i<=PYREBORN_LASH_TICKS;++i)
        assert(T(a,0,0,0,0,0,0)==(i==PYREBORN_LASH_HIT?PYREBORN_LASH_STRIKE:PYREBORN_NONE));
    assert(a.phase==PYREBORN_IDLE);
    assert(T(a,1,1,0,0,0,0)==PYREBORN_NONE);
    for(int i=0;i<PYREBORN_CHARGE_READY+20;++i)assert(T(a,1,0,0,0,0,0)==PYREBORN_NONE);
    assert(a.ticks==PYREBORN_CHARGE_READY);
    assert(T(a,0,0,1,0,0,0)==PYREBORN_ERUPTION_START);
    for(int i=1;i<=PYREBORN_ERUPTION_TICKS;++i)
        assert(T(a,0,0,0,0,0,0)==(i==PYREBORN_ERUPTION_HIT?PYREBORN_ERUPTION_STRIKE:PYREBORN_NONE));
    assert(T(a,0,0,0,1,1,0)==PYREBORN_NONE);
    assert(T(a,0,0,0,0,0,1)==PYREBORN_CINDER_START);
    assert(a.cinderEmit==PYREBORN_CINDER_EMIT&&a.cinderCooldown==PYREBORN_CINDER_COOLDOWN);
    assert(T(a,0,0,0,1,1,0)==PYREBORN_NONE);
    assert(T(a,0,0,0,0,0,1)==PYREBORN_NONE);
    assert(a.cinderEmit==PYREBORN_CINDER_EMIT-2);
    /* While Cinderwake is active a wall can be placed on independent R hold. */
    assert(T(a,0,0,0,1,1,0)==PYREBORN_NONE);
    for(int i=0;i<PYREBORN_WALL_READY+20;++i)assert(T(a,0,0,0,1,0,0)==PYREBORN_NONE);
    assert(a.ticks==PYREBORN_WALL_READY&&a.cinderEmit>0);
    assert(T(a,0,0,0,0,0,1)==PYREBORN_WALL_START);
    for(int i=1;i<=PYREBORN_WALL_TICKS;++i)
        assert(T(a,0,0,0,0,0,0)==(i==PYREBORN_WALL_HIT?PYREBORN_WALL_PLACE:PYREBORN_NONE));
    idle(&a,PYREBORN_CINDER_EMIT);assert(a.cinderEmit==0);
    /* Lifetime and attack cadence independent of pose and renderer. */
    unsigned life=PYREBORN_CINDER_LIFE;
    for(int i=0;i<PYREBORN_CINDER_LIFE;++i){assert(life>0);life=PyrebornFireAge(life);}
    assert(!life&&!PyrebornFireAge(0));
    unsigned pulses=0;
    for(unsigned i=0;i<48;++i)pulses+=PyrebornFirePulse(i);
    assert(pulses==4);
    assert(T(a,1,1,0,1,1,0)==PYREBORN_NONE&&a.phase==PYREBORN_IDLE);
    assert(T(a,0,0,0,1,1,0)==PYREBORN_NONE);
    assert(T(a,0,0,0,0,0,1)==PYREBORN_CINDER_START);
    assert(PyrebornActions_Tick(&a,0,1,0,0,0,0,0)==PYREBORN_NONE&&a.cinderEmit==0&&a.phase==PYREBORN_IDLE);
    assert(PyrebornStrikeAllowed(1,10,11,1,1,1,1));
    assert(PyrebornStrikeAllowed(1,~0u,0,1,1,1,1));
    assert(!PyrebornStrikeAllowed(1,10,10,1,1,1,1));
    assert(!PyrebornStrikeAllowed(1,10,12,1,1,1,1));
    assert(!PyrebornStrikeAllowed(0,10,11,1,1,1,1));
    for(int i=0;i<4;++i){int v[]={1,1,1,1};v[i]=0;assert(!PyrebornStrikeAllowed(1,10,11,v[0],v[1],v[2],v[3]));}
    /* The visible R-hold placement threshold is the actual release threshold. */
    PyrebornActions fresh={0};
    assert(T(fresh,0,0,0,1,1,0)==PYREBORN_NONE);
    for(int i=1;i<PYREBORN_R_HOLD;++i)assert(T(fresh,0,0,0,1,0,0)==PYREBORN_NONE);
    assert(fresh.ticks==PYREBORN_R_HOLD);
    assert(T(fresh,0,0,0,0,0,1)==PYREBORN_WALL_START);
    assert(PyrebornPlacementAllowed(1,1,1,1,1,1));
    for(int i=0;i<6;++i){int v[]={1,1,1,1,1,1};v[i]=0;assert(!PyrebornPlacementAllowed(v[0],v[1],v[2],v[3],v[4],v[5]));}
    puts("Pyreborn actions, duration, cadence and exact collision gating passed");
    return 0;
}
