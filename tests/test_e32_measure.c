#include <assert.h>
#include <stdio.h>
#include "e17_measure.h"
#include "e25_limits.h"
#include "e19_diag.h"

int main(void){
    E13Config c={.cap=5,.mask=3,.generation=1};
    c.fit[0]=(E13Fit){.n=2,.p={{0,0},{1000000,300000}}};
    assert(e13_fit(&c.fit[0]));
    E16Measure q=e16_measure(&c,0,1,0,0,100,true);
    assert(q.pre_dv==0&&q.post_dv==3&&q.energy_mj==0);
    assert(e32_energy_uncertain(&q)&&!e32_energy_protection_valid(&q));
    E16Measure normal=e16_measure(&c,1000,900,0,0,100,true);
    assert(e32_energy_protection_valid(&normal)&&normal.energy_mj>0);
    E16Measure bad=e16_measure(&c,0,2,0,0,100,true);
    assert(!(bad.flags&E16_ENERGY)&&!e32_energy_protection_valid(&bad));
    assert(!(e16_measure(&c,1,2,0,0,100,true).flags&E16_ENERGY));
    assert(!(e16_measure(&c,0,1,0,0,0,true).flags&E16_ENERGY));
    assert(!(e16_measure(&c,0,1,0,0,100,false).flags&E16_ENERGY));
    assert(!(e16_measure(&c,4095,4095,0,0,100,true).flags&E16_ENERGY));
    assert(!(e16_measure(&c,1000,1001,0,0,100,true).flags&E16_ENERGY));
    c.mask=0;assert(!(e16_measure(&c,0,1,0,0,100,true).flags&E16_ENERGY));c.mask=3;
    c.fit[0]=(E13Fit){.n=2,.p={{0,0},{1000000,500000}}};
    assert(e13_fit(&c.fit[0]));
    assert(!(e16_measure(&c,0,1,0,0,100,true).flags&E16_ENERGY));

    E16Window fixed={0};e16_add_pulse(&fixed,100,&q);e16_advance(&fixed,500000);
    assert(fixed.valid&&fixed.done_count==1&&fixed.power_dw==0);
    E17Rolling w;
    uint32_t base=UINT32_MAX-1000u;
    e17_reset(&w,base,500000);
    e17_push(&w,base+10,&q,true,0);
    e17_push(&w,base+20,&normal,true,10);
    /* Window full with corrected pulse at left boundary but not expired. */
    e17_roll(&w,base+500000);
    assert(w.ready&&w.n==2&&w.bad==0&&w.uncertain==1&&w.lamp_bad==0);
    assert(e17_power(&w)==(normal.energy_mj+50)/100);
    assert(!e32_power_protection_valid(&w));
    E25Settings x={100,1,3,0,0};E25Runtime r={0};E23Value lamp={0,true};
    e25_epoch(&r,x);e25_pulse(&r,x,(E23Value){q.energy_mj,e32_energy_protection_valid(&q)},lamp);
    assert(e25_trip(&r,x)&E23_ENERGY);
    e25_power(&r,x,true,(E23Value){e17_power(&w),e32_power_protection_valid(&w)},lamp);
    assert(e25_trip(&r,x)&E23_POWER);
    e17_roll(&w,base+500010);assert(w.uncertain==0&&w.n==1&&e32_power_protection_valid(&w));
    e17_push(&w,base+500011,&bad,true,0);assert(w.bad==1&&!e32_power_protection_valid(&w));
    assert(e17_power(&w)==0);
    e17_reset(&w,0,500000);assert(!w.uncertain&&!w.bad&&!e32_power_protection_valid(&w));
    assert(e32_timing_valid(false,false,16050,150000000u)==(1u<<11));
    assert(e32_timing_valid(false,true,16050,150000000u)==((1u<<11)|(1u<<12)));
    assert(e32_timing_valid(false,true,16050,0)==(1u<<11));
    assert(!e32_timing_valid(false,false,0,0)&&!e32_timing_valid(true,false,16050,0));
    puts("E32 zero-floor estimate, strict energy/power policy, rolling expiry/wrap and retained width PASS");
}
