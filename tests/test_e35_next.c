#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "e17_measure.h"

int main(void){
    E13Fit f={.n=2,.p={{0,0},{1000000,300000}}};
    assert(e13_fit(&f));
    E17History h={0};E35Next s={0};
    uint32_t mj,ref,scan;
    assert(e35_next_value(&s,&f,10,1,100,2000,true,false,&mj)==E33_NEXT_NO_HISTORY&&!mj);
    assert(!e35_off_sample(100,107,&scan));
    assert(e35_off_sample(100,108,&scan)&&scan==105);
    assert(e35_off_sample(UINT32_MAX-5u,5u,&scan)&&scan==2u);
    e17_residual(&h,1000);
    e35_next_capture(&s,&h,1,100,500);
    assert(e17_predict(&h,10,1500,&ref));
    assert(e35_next_value(&s,&f,10,1,1100,2000,true,true,&mj)==E33_NEXT_OK&&mj==ref);
    /* While the next pulse is active, use only the previously paired
       off-bus and residual snapshot, not a newly modified residual mean. */
    e17_residual(&h,1400);
    assert(e35_next_value(&s,&f,10,1,1900,2000,true,true,&mj)==E33_NEXT_OK&&mj==ref);
    assert(e35_next_value(&s,&f,10,1,2125,2000,true,true,&mj)==E33_NEXT_BUSY&&!mj);
    assert(e35_next_value(&s,&f,10,2,1100,2000,true,true,&mj)==E33_NEXT_BUSY&&!mj);
    assert(e35_next_value(&s,&f,10,1,1100,2000,false,true,&mj)==E33_NEXT_CONTEXT&&!mj);
    assert(e35_next_value(&s,&f,10,1,1100,2000,true,false,&mj)==E33_NEXT_NO_HISTORY&&!mj);
    e35_next_capture(&s,&h,1,UINT32_MAX-100u,500);
    assert(e17_predict(&h,10,1500,&ref));
    assert(e35_next_value(&s,&f,10,1,300,10,true,true,&mj)==E33_NEXT_OK&&mj==ref);
    e35_next_capture(&s,&h,1,100,1001); /* genuine out of calibrated range */
    assert(e35_next_value(&s,&f,10,1,101,10,true,true,&mj)==E33_NEXT_BUS&&!mj);
    e35_next_capture(&s,&h,1,100,1); /* residual higher than bus */
    assert(e35_next_value(&s,&f,10,1,101,10,true,true,&mj)==E33_NEXT_RESIDUAL&&!mj);
    h=(E17History){0};e17_residual(&h,0);e35_next_capture(&s,&h,2,100,0);
    assert(e35_next_value(&s,&f,10,2,101,10,true,true,&mj)==E33_NEXT_OK&&!mj);
    h=(E17History){0};e35_next_capture(&s,&h,2,100,0);
    assert(!s.present);
    puts("E35 off-scan prediction snapshot, age, context, invalid data and wrap PASS");
}
