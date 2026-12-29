#include <assert.h>
#include <stdio.h>
#include "e17_measure.h"

int main(void){
    E17Rolling w={0};
    E17Integral a={0};
    assert(e40_power_reason(false,&w,false)==E40_CONTEXT);
    e17_reset(&w,0,e17_window(50));
    assert(w.duration==2000000u);
    assert(e40_power_reason(true,&w,false)==E40_WARMUP);
    E16Measure good={.flags=E16_ENERGY,.energy_mj=100};
    E16Measure invalid={0};
    e17_push(&w,1,&good,true,100);
    e17_push(&w,1000000,&invalid,false,0);
    e17_roll(&w,2000000);
    assert(e40_power_reason(true,&w,false)==E40_BAD_SAMPLE);
    assert(e40_power_reason(true,&w,true)==E40_BAD_SAMPLE);
    assert(!e32_power_protection_valid(&w));
    e17_roll(&w,3000000);
    assert(e40_power_reason(true,&w,false)==E40_VALID);
    assert(e40_power_reason(true,&w,true)==E40_VALID);
    w.overflow=1;
    assert(e40_power_reason(true,&w,false)==E40_OVERFLOW);
    assert(e40_iv_reason(&a,0,true)==E40_EMPTY);
    assert(e40_iv_reason(&a,1,false)==E40_EPOCH);
    assert(e40_iv_reason(&a,1,true)==E40_COUNT);
    a.n=1;a.bad=1;
    assert(e40_iv_reason(&a,1,true)==E40_BAD_SAMPLE);
    a.bad=0;a.sum=-1;
    assert(e40_iv_reason(&a,1,true)==E40_NEGATIVE);
    a.sum=0;
    assert(e40_iv_reason(&a,1,true)==E40_VALID);
    puts("E40 diagnostic-only invalidity classification and low-frequency expiry PASS");
}
