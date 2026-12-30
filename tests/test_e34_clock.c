#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "e03_sync.h"
#include "e13_live.h"
#include "e29_collector.h"

int main(void)
{
    assert(SYNC_CLOCK==170000000u && SYNC_TIMER_HZ==42500000u);
    assert(SYNC_PERIOD==340u && SYNC_BLOCK_CYCLES==87040u);
    /* Sweep the full admitted frequency range, including extreme duty and
       odd microsecond widths. Compare hardware ARR periods independently. */
    for(uint32_t f=5;f<=29999;f++){
        uint32_t max=50u*(1000000u/f);
        if(max>800000u)max=800000u;
        const uint32_t widths[]={10,11,max-1,max};
        for(unsigned j=0;j<4;j++){
            SyncPlan p; uint32_t w=widths[j];
            assert(sync_plan(f,w,&p)&&p.low>0);
            assert(p.width==(p.high+1u)*4u);
            assert(p.period==(p.high+p.low+2u)*4u);
            /* One timer count rounding plus the existing two ARR +1 counts. */
            uint64_t ideal=17000000000ULL/f;
            assert(p.period>=ideal && p.period-ideal<=8u);
            assert(p.width>=w*170u+68u && p.width<=w*170u+72u);
        }
    }
    assert(sync_phase_clear(14,100,325));
    assert(!sync_phase_clear(13,100,325));
    assert(!sync_phase_clear(14,100,326));
    E10Clock c={.cycles=UINT32_MAX-100000u,.ms=100u};
    uint32_t t=c.cycles+170000u;
    assert(e10_clock(&c,t)==101u);
    assert(e10_clock(&c,t+169999u)==101u);
    assert(e10_clock(&c,t+170000u)==102u);
    for(uint32_t b=0;b<=200;b++){
        uint32_t ticks=e29_gate_tick(b);
        assert(2u*ticks>=85u*(b+2u) && 2u*ticks<85u*(b+2u)+2u);
        assert(e29_window(ticks+170u,b));
        assert(!e29_window(ticks+169u,b));
    }
    assert(!e29_window(UINT32_MAX,201u));
    puts("E34 clock full frequency sweep, physical margins, DMA deadline, DWT wrap PASS");
}
