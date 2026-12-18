#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "e17_measure.h"
static void fit(E13Config *c){
    const uint32_t raw[2][10]={{0,648250,789438,1049813,1317438,1533688,1788625,2035625,2579625,3210250},
         {0,650625,792438,1054188,1323063,1540438,1796438,2044625,2591250,3225188}};
    const uint32_t volts[]={0,164900,200700,266500,333400,387200,450700,511900,646000,801000};
    for(unsigned i=0;i<2;++i)for(unsigned j=0;j<10;++j)assert(e13_add(&c->fit[i],raw[i][j],volts[j]));
}
int main(void){
    E13Config c={.mask=7,.cap=5,.generation=2};fit(&c);
    E17Scales s;e17_prepare(&s,&c);assert(s.valid);
    unsigned maxerr=0;
    for(unsigned i=0;i<2;++i)for(unsigned raw=0;raw<4096;++raw){
        uint32_t mv;uint16_t v=e17_voltage(&s.voltage[i],raw);
        if(raw*1000u>c.fit[i].p[9].raw){assert(v==E17_INVALID);continue;}
        assert(e13_scale(&c.fit[i],raw*1000u,&mv));
        unsigned err=(unsigned)abs((int)v-(int)((mv+50u)/100u));if(err>maxerr)maxerr=err;
        assert(err<=1);
    }
    /* Dense and non-integer knots, partial last cell, many cell tags. */
    E13Fit dense={0};E17Scale ds;
    assert(e13_add(&dense,750,0));
    for(unsigned j=1;j<10;++j)assert(e13_add(&dense,51000+j*500u,j*100000u));
    e17_prepare_voltage(&ds,&dense);
    assert(ds.n&&ds.knot_n<=11);
    for(unsigned raw=0;raw<4096;++raw){
        uint16_t v=e17_voltage(&ds,raw),ref=e17_voltage_segment(&ds,raw);
        if(ref==E17_INVALID)assert(v==ref);else assert(abs((int)v-(int)ref)<=1);
    }
    for(unsigned raw=0;raw<4095;++raw)
        assert(abs((int)e17_current(&s,raw)-(int)((e15_current_ma(raw*1000,0,0,0)+50)/100))<=1);
    c.izero=1765;c.ihigh=100000;c.iref=16000;assert(e15_current_gain_valid(c.izero,c.ihigh,c.iref));
    e17_prepare(&s,&c);
    for(unsigned raw=0;raw<4095;++raw)
        assert(abs((int)e17_current(&s,raw)-(int)((e15_current_ma(raw*1000,c.izero,c.ihigh,c.iref)+50)/100))<=1);
    assert(e17_current(&s,4095)==E17_INVALID);
    E17Integral a={0};uint16_t v[256][3];for(unsigned j=0;j<256;++j){v[j][0]=3000;v[j][1]=300;v[j][2]=180;}
    uint32_t mj=0;
    int64_t expected=0;
    for(unsigned b=0;b<1000;++b){
        e17_integrate(&a,&s,v,256);
        expected+=256*(int64_t)((int32_t)e17_voltage(&s.voltage[0],3000)-e17_voltage(&s.voltage[1],180))*e17_current(&s,300);
    }
    assert(a.n==256000&&a.bad==0&&a.sum==expected&&e17_integral_mj(&a,&mj)&&mj==(expected+25000)/50000);
    v[0][2]=4095;e17_integrate(&a,&s,v,1);assert(!e17_integral_mj(&a,&mj));
    a=(E17Integral){0};v[0][0]=0;v[0][2]=3000;e17_integrate(&a,&s,v,1);assert(a.neg==1&&!e17_integral_mj(&a,&mj));
    E17History h={0};assert(!e17_predict(&h,5,6000,&mj));
    e17_residual(&h,4000);e17_residual(&h,4200);e17_residual(&h,3800);e17_residual(&h,3900);
    assert(e17_mean(&h)==3975&&e17_predict(&h,5,6000,&mj)&&mj==505);
    e17_residual(&h,4300);assert(e17_mean(&h)==4050&&!e17_predict(&h,5,3999,&mj));
    assert(e17_window(5)==20000000&&e17_window(50)==2000000&&e17_window(100)==1000000&&e17_window(200)==500000&&e17_window(29999)==500000);
    E17Rolling w;uint32_t t=UINT32_MAX-250000u;
    e17_reset(&w,t,1000000);E16Measure e={.flags=E16_ENERGY,.energy_mj=10000};
    e17_push(&w,t+100u,&e,true,12000);assert(!w.ready);
    e17_push(&w,t+500100u,&e,true,14000);e17_roll(&w,t+1000000u);
    assert(w.ready&&w.n==2&&e17_power(&w)==100&&e18_lamp_power(&w)==130);
    e17_roll(&w,t+1000100u);assert(w.n==1&&e17_power(&w)==50&&e18_lamp_power(&w)==70);
    e.flags=0;e17_push(&w,t+1000200u,&e,false,99);assert(w.bad==1&&!e17_power(&w)&&w.lamp_bad==1&&!e18_lamp_power(&w));
    e17_roll(&w,t+2000200u);assert(w.n==0&&w.bad==0&&e17_power(&w)==0);
    e17_reset(&w,0,500000);e.flags=E16_ENERGY;e.energy_mj=30000000;
    for(unsigned i=0;i<10000;++i){e17_push(&w,1667u*i,&e,true,1000);assert(!w.overflow&&w.n<=300);}
    assert(w.ready&&w.n==300&&e17_power(&w)==90000000&&e18_lamp_power(&w)==3000);
    printf("E17 integration, exact calibration comparison (max %u d-unit), residual, window, high-rate ring and wrap PASS\n",maxerr);
}
