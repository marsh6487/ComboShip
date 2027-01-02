#include <assert.h>
#include <stdio.h>
#include "combo/gameplay/nightstalker/NightstalkerActions.h"
#define T(a,b,bp,br,r,rp,rr,z) NightstalkerActions_Tick(&(a),1,b,bp,br,r,rp,rr,z)
static void idle(NightstalkerActions* a,int n) {
    while(n--)assert(T(*a,0,0,0,0,0,0,0)==NIGHTSTALKER_NONE);
}
static void swipe(NightstalkerActions* a,int side) {
    assert(T(*a,1,1,0,0,0,0,0)==NIGHTSTALKER_NONE);
    assert(T(*a,0,0,1,0,0,0,0)==NIGHTSTALKER_NONE);
    assert(a->phase==NIGHTSTALKER_SLASH&&a->side==side);
    for(int i=1;i<=NIGHTSTALKER_SLASH_TICKS;i++)
        assert(T(*a,0,0,0,0,0,0,0)==(i==NIGHTSTALKER_SLASH_HIT?NIGHTSTALKER_CLAW:NIGHTSTALKER_NONE));
    assert(a->phase==NIGHTSTALKER_IDLE);
}
int main(void) {
    NightstalkerActions a={0};
    assert(NIGHTSTALKER_ENTRY_COST==4);
    NightstalkerActions_Enter(&a);
    idle(&a,NIGHTSTALKER_ACTIVATE_TICKS);
    swipe(&a,0);swipe(&a,1);
    assert(T(a,1,1,0,0,0,0,0)==NIGHTSTALKER_NONE);
    for(int i=0;i<NIGHTSTALKER_CHARGE_READY+10;i++)assert(T(a,1,0,0,0,0,0,0)==NIGHTSTALKER_NONE);
    assert(a.ticks==NIGHTSTALKER_CHARGE_READY);
    assert(T(a,0,0,1,0,0,0,0)==NIGHTSTALKER_NONE);
    for(int i=1;i<=NIGHTSTALKER_RUPTURE_TICKS;i++)
        assert(T(a,0,0,0,0,0,0,0)==(i==NIGHTSTALKER_RUPTURE_HIT?NIGHTSTALKER_BURST:NIGHTSTALKER_NONE));
    assert(T(a,0,0,0,1,1,0,0)==NIGHTSTALKER_NONE);
    assert(T(a,0,0,0,0,0,1,0)==NIGHTSTALKER_DASH_START);
    for(int i=1;i<=NIGHTSTALKER_DASH_TICKS;i++){
        assert(T(a,0,0,0,0,0,0,0)==NIGHTSTALKER_NONE);
        assert(NightstalkerDashMoving(&a)==(i>=NIGHTSTALKER_DASH_BEGIN&&i<NIGHTSTALKER_DASH_END));
    }
    assert(a.mobilityCooldown);
    assert(T(a,0,0,0,1,1,0,1)==NIGHTSTALKER_NONE); /* ambush cooldown */
    idle(&a,NIGHTSTALKER_MOBILITY_COOLDOWN);
    assert(T(a,0,0,0,1,1,0,0)==NIGHTSTALKER_NONE);
    for(int i=2;i<=NIGHTSTALKER_R_HOLD;i++)
        assert(T(a,0,0,0,1,0,0,0)==(i==NIGHTSTALKER_R_HOLD?NIGHTSTALKER_VEIL_START:NIGHTSTALKER_NONE));
    for(int i=1;i<=NIGHTSTALKER_VEIL_TICKS+10;i++){
        assert(T(a,0,0,0,1,0,0,0)==NIGHTSTALKER_NONE);
        assert(NightstalkerVeilProtects(&a,1)==(i>=NIGHTSTALKER_VEIL_BEGIN&&i<NIGHTSTALKER_VEIL_END));
        assert(!NightstalkerVeilProtects(&a,0));
    }
    idle(&a,NIGHTSTALKER_VEIL_COOLDOWN);
    assert(T(a,0,0,0,1,1,0,1)==NIGHTSTALKER_AMBUSH_START);
    for(int i=1;i<=NIGHTSTALKER_AMBUSH_TICKS;i++){
        assert(T(a,0,0,0,0,0,0,1)==(i==NIGHTSTALKER_AMBUSH_WARP?NIGHTSTALKER_AMBUSH_LAND:NIGHTSTALKER_NONE));
        assert(NightstalkerFullyHidden(&a)==(i>=NIGHTSTALKER_AMBUSH_WARP-1&&i<=NIGHTSTALKER_AMBUSH_WARP+1));
    }
    assert(a.phase==NIGHTSTALKER_IDLE);
    assert(T(a,1,1,0,0,0,0,0)==NIGHTSTALKER_NONE);
    assert(NightstalkerActions_Tick(&a,0,1,0,0,0,0,0,0)==NIGHTSTALKER_NONE&&a.phase==NIGHTSTALKER_IDLE);
    assert(NightstalkerStrikeAllowed(1,10,11,1,1,1,1));
    assert(NightstalkerStrikeAllowed(1,~0u,0,1,1,1,1));
    assert(!NightstalkerStrikeAllowed(1,10,10,1,1,1,1));
    assert(!NightstalkerStrikeAllowed(1,10,12,1,1,1,1));
    for(int i=0;i<5;i++){
        int v[]={1,1,1,1,1};v[i]=0;
        assert(NightstalkerPhaseCollisionAllowed(v[0],v[1],v[2],v[3],v[4]));
    }
    assert(!NightstalkerPhaseCollisionAllowed(1,1,1,1,1));
    for(int i=0;i<7;i++){
        int v[]={1,1,1,1,1,1,1};v[i]=0;
        assert(!NightstalkerAmbushAllowed(v[0],v[1],v[2],v[3],v[4],v[5],v[6]));
    }
    assert(NightstalkerAmbushAllowed(1,1,1,1,1,1,1));
    puts("Nightstalker native action timing and collision gating passed");
    return 0;
}
