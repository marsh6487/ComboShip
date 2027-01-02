#include <assert.h>
#include <stdio.h>
#include "combo/gameplay/luminary/LuminaryActions.h"

int main(void) {
    LuminaryActions a;
    LuminaryActions_Enter(&a);
    for (int i=0; i<LUMINARY_ACTIVATE_TICKS; ++i)
        assert(!LuminaryActions_Tick(&a,1,0,1,i==0,0,0));
    assert(a.phase==LUMINARY_IDLE);
    assert(!LuminaryActions_Tick(&a,1,0,1,0,0,0)); /* held through activation */
    assert(a.phase==LUMINARY_IDLE);
    assert(!LuminaryActions_Tick(&a,1,0,1,1,0,0));
    for (int i=1;i<LUMINARY_GATHER_TICKS;++i) assert(!LuminaryActions_Tick(&a,1,0,1,0,0,0));
    assert(a.phase==LUMINARY_CONDENSE);
    assert(!LuminaryActions_Tick(&a,1,0,0,0,0,0));
    assert(a.phase==LUMINARY_IDLE); /* early release */
    for(int i=0;i<LUMINARY_CHARGE_TICKS;++i) {
        assert(!LuminaryActions_Tick(&a,1,0,1,i==0,0,0));
        assert(a.ticks==i+1);
        assert(a.phase==(i+1==LUMINARY_CHARGE_TICKS ? LUMINARY_CHARGED :
                         i+1>=LUMINARY_GATHER_TICKS ? LUMINARY_CONDENSE : LUMINARY_GATHER));
    }
    assert(a.phase==LUMINARY_CHARGED);
    for(int i=0;i<100000;++i) assert(!LuminaryActions_Tick(&a,1,0,1,0,0,0));
    assert(a.phase==LUMINARY_CHARGED && a.ticks==LUMINARY_CHARGE_TICKS);
    assert(LuminaryActions_Tick(&a,1,0,0,0,0,0)==LUMINARY_FIRE);
    for(int i=0;i<LUMINARY_DISCHARGE_TICKS;++i) {
        assert(!LuminaryActions_Tick(&a,1,0,1,i==0,0,0));
        assert(a.phase==(i+1==LUMINARY_DISCHARGE_TICKS?LUMINARY_RECOVER:LUMINARY_DISCHARGE));
    }
    assert(a.phase==LUMINARY_RECOVER);
    for(int i=0;i<LUMINARY_RECOVERY_TICKS;++i) {
        assert(!LuminaryActions_Tick(&a,1,0,1,0,0,0));
        assert(a.phase==(i+1==LUMINARY_RECOVERY_TICKS?LUMINARY_IDLE:LUMINARY_RECOVER));
    }
    assert(a.phase==LUMINARY_IDLE);
    assert(!LuminaryActions_Tick(&a,1,0,1,1,1,1));
    assert(a.phase==LUMINARY_AIM); /* R priority */
    assert(LuminaryActions_Tick(&a,1,0,1,0,0,0)==LUMINARY_SEND_ANCHOR);
    assert(a.phase==LUMINARY_FLIGHT);
    assert(!LuminaryActions_Tick(&a,1,0,1,1,1,1)); /* no extra action in flight */
    assert(!LuminaryActions_Tick(&a,0,0,0,0,0,0));
    assert(a.phase==LUMINARY_IDLE);
    assert(!LuminaryActions_Tick(&a,1,1,0,0,1,1));
    assert(a.phase==LUMINARY_IDLE); /* no first-person anchor */
    for(int i=0;i<LUMINARY_CHARGE_TICKS;++i) assert(!LuminaryActions_Tick(&a,1,1,1,i==0,0,0));
    assert(a.phase==LUMINARY_CHARGED);
    assert(!LuminaryActions_Tick(&a,0,1,1,0,0,0)); /* interrupted charge */
    assert(a.phase==LUMINARY_IDLE);
    assert(!LuminaryActions_Tick(&a,1,1,0,0,0,0)); /* stale release cannot fire */
    assert(!LuminaryActions_Tick(&a,1,0,0,0,1,1));
    assert(a.phase==LUMINARY_AIM);
    assert(!LuminaryActions_Tick(&a,1,1,0,0,1,0)); /* entering first-person cancels anchor */
    assert(a.phase==LUMINARY_IDLE);
    assert(LuminaryLandingAllowed(1,1,1,1,1,1,1,1,1));
    for(int i=0;i<9;i++){
        int v[9]={1,1,1,1,1,1,1,1,1}; v[i]=0;
        assert(!LuminaryLandingAllowed(v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8]));
    }
    puts("PASS: Luminary arm, charge timing, indefinite hold, release/recovery, input priority, interruption and fail-closed landing predicate");
    return 0;
}
