#include <assert.h>
#include <stdio.h>
#include "e17_measure.h"
int main(void){
    E13Config c={.cap=5,.mask=4,.generation=1};
    c.fit[1]=(E13Fit){.n=2,.p={{0,0},{1000000,100000}}};
    assert(e13_fit(&c.fit[1]));
    E17Scales s;
    e17_prepare(&s,&c);
    assert(e17_voltage(&s.voltage[1],100)==100&&!s.valid&&!s.current_valid&&!s.voltage[0].n);
    c.mask=6;e17_prepare(&s,&c);
    assert(!s.valid&&s.current_valid);
    /* Deliberately differing maxima: 10 V and low current vs 12 V and high current. */
    uint16_t rows[][3]={{100,100,100},{100,3300,120},{100,0,999}};
    E17Integral a={0};
    e33_integrate(&a,&s,rows,2,0);
    uint16_t x=e33_vce(e17_voltage(&s.voltage[1],100),e17_current(&s,100));
    uint16_t y=e33_vce(e17_voltage(&s.voltage[1],120),e17_current(&s,3300));
    assert(x>y&&a.vce_peak==x&&a.vce_seen&&!a.vce_bad&&a.bad==2);
    assert(e33_vce(70,5000)==20&&e33_vce(1,5000)==0);
    a=(E17Integral){0};e33_integrate(&a,&s,rows,2,1);
    assert(a.vce_peak==y&&a.vce_seen&&!a.vce_bad);
    a=(E17Integral){0};e33_integrate(&a,&s,rows,2,2);assert(!a.vce_seen);
    rows[1][1]=4095;a=(E17Integral){0};e33_integrate(&a,&s,rows,2,0);assert(a.vce_bad&&a.vce_seen);
    rows[1][1]=3300;c.mask=7;c.fit[0]=c.fit[1];e17_prepare(&s,&c);
    e33_integrate(&(E17Integral){0},&s,rows,2,0);
    a=(E17Integral){0};e33_integrate(&a,&s,rows,2,0);
    E17Integral b={0};e17_integrate(&b,&s,rows,2);
    assert(s.valid&&a.sum==b.sum&&a.n==b.n&&a.bad==b.bad&&a.neg==b.neg);
    assert(e33_next_reason(false,true,true,true,true,true)==E33_NEXT_CONTEXT);
    assert(e33_next_reason(true,false,true,true,true,true)==E33_NEXT_BUSY);
    assert(e33_next_reason(true,true,false,true,true,true)==E33_NEXT_BUSY);
    assert(e33_next_reason(true,true,true,false,false,false)==E33_NEXT_NO_HISTORY);
    assert(e33_next_reason(true,true,true,true,false,false)==E33_NEXT_BUS);
    assert(e33_next_reason(true,true,true,true,true,false)==E33_NEXT_RESIDUAL);
    assert(e33_next_reason(true,true,true,true,true,true)==E33_NEXT_OK);
    puts("E33 independent scales, paired VCE, blanking, invalid measurement, unchanged lamp integral, NEXT E reasons PASS");
}
