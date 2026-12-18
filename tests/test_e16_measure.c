#include "e16_measure.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 E13Config c={.cap=5,.mask=3,.generation=1};
 assert(e13_add(&c.fit[0],0,0));assert(e13_add(&c.fit[0],3000000,900000));
 E16Measure m=e16_measure(&c,2000,1000,62,0,50,true);
 assert(m.flags==(E16_PRE|E16_POST|E16_I|E16_CAP|E16_ENERGY));
 assert(m.pre_dv==6000&&m.post_dv==3000&&m.i_da==100&&m.energy_mj==675);
 E16Measure p=e16_measure(&c,3000,1000,4095,0,1,true);
 assert(!(p.flags&E16_I)&&(p.flags&E16_SHORT)&&(p.flags&E16_ENERGY));
 p=e16_measure(&c,3100,1000,0,0,50,true);assert((p.flags&E16_PRE_EST)&&!(p.flags&E16_ENERGY));
 p=e16_measure(&c,1000,2000,0,0,50,true);assert((p.flags&E16_RISING_V)&&!p.energy_mj);
 p=e16_measure(&c,2000,1000,0,0,50,false);assert(!(p.flags&E16_ENERGY));
 p=e16_measure(&c,4095,1000,0,0,50,true);assert(!(p.flags&E16_PRE)&&!(p.flags&E16_ENERGY));
 c.mask=2;p=e16_measure(&c,2000,1000,62,0,50,true);assert((p.flags&E16_I)&&!(p.flags&E16_ENERGY));
 c.mask=3;c.cap=60000;assert(e13_add(&c.fit[0],4000000,1000000));
 p=e16_measure(&c,4000,0,0,0,50,true);assert(p.energy_mj==30000000);
 E16Window w={0};e16_add_pulse(&w,0,&m);e16_add_pulse(&w,499999,&m);
 e16_add_pulse(&w,500000,&m);assert(w.ready&&w.end==500000&&w.done_count==2&&w.power_dw==14&&w.valid);
 p.flags=0;e16_add_pulse(&w,500001,&p);e16_advance(&w,1000000);assert(!w.valid&&w.done_bad==1&&w.done_count==2&&w.power_dw==0);
 e16_advance(&w,1500000);assert(w.valid&&w.done_count==0&&w.power_dw==0);
 w=(E16Window){.start=UINT32_MAX-499999u};e16_add_pulse(&w,UINT32_MAX,&m);e16_advance(&w,0);assert(w.ready&&w.end==0&&w.done_count==1&&w.power_dw==7);
 puts("E16 calibrated endpoints, flags, energy, bounds, average windows and wrap PASS");
}
