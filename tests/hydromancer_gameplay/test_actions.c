#include <assert.h>
#include <stdio.h>
#include "combo/gameplay/hydromancer/HydromancerActions.h"
#define tick(b,p,r,fp) HydroActions_Tick(&a,1,fp,b,p,r)
static void ready(HydroActions* a) {
    HydroActions_Enter(a);
    for (int i=0;i<HYDRO_GATHER_TICKS;i++)
        assert(HydroActions_Tick(a,1,0,1,i==0,0)==0);
    assert(a->gathering==0);
    assert(HydroActions_Tick(a,1,0,0,0,0)==0);
}
int main(void) {
    HydroActions a;
    assert(HYDRO_ENTRY_COST==4);
    ready(&a);
    assert(tick(1,1,0,0)==0);
    assert(tick(0,0,0,0)==HYDRO_BOLT);
    assert(a.hand==1);
    for(int i=0;i<5;i++) assert(tick(0,0,0,0)==0);
    assert(tick(1,1,0,0)==0);
    assert(tick(0,0,0,0)==HYDRO_BOLT);
    assert(a.hand==0);
    ready(&a);
    int torrents=0;
    for(int i=0;i<30;i++){
        unsigned event=tick(1,i==0,0,0);
        assert(!(event & (HYDRO_WAVE|HYDRO_BARRIER|HYDRO_BOLT)));
        torrents += !!(event & HYDRO_TORRENT);
    }
    assert(torrents==5);
    assert(tick(0,0,0,0)==0);
    ready(&a);
    int barriers=0, waves=0;
    for(int i=0;i<40;i++){
        unsigned event=tick(1,i==0,1,0);
        assert(!(event & (HYDRO_TORRENT|HYDRO_BOLT)));
        barriers += !!(event & HYDRO_BARRIER);
        waves += !!(event & HYDRO_WAVE);
    }
    assert(barriers==5 && waves==1);
    assert(tick(0,0,0,0)==0);
    assert(tick(1,1,1,0)&HYDRO_WAVE);
    assert(tick(0,0,0,0)==0);
    ready(&a);
    assert(tick(1,1,1,1)==0);
    assert(tick(0,0,1,1)==HYDRO_BOLT);
    for(int i=0;i<30;i++) {
        unsigned event=tick(1,i==0,1,1);
        assert(!(event & (HYDRO_WAVE|HYDRO_BARRIER|HYDRO_BOLT)));
    }
    assert(tick(0,0,1,1)==0);
    ready(&a);
    assert(tick(1,1,0,0)==0);
    assert(HydroActions_Tick(&a,0,0,1,0,0)==0);
    assert(tick(0,0,0,0)==0);
    assert(tick(1,0,0,0)==0);
    for(int i=0;i<20;i++) assert(tick(1,0,0,0)==0);
    assert(tick(0,0,0,0)==0);
    puts("PASS hydromancer activation, alternate-hand bolts, held torrent, barrier cadence, wave cooldown, first-person limits, interrupted input");
}
