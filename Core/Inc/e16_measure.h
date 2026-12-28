#ifndef E16_MEASURE_H
#define E16_MEASURE_H
#include "e13_cal.h"
/* ADC samples at rising boundary -3 and falling boundary +3. This
 * guard avoids the GPIO bracket; it is not a guarantee of analog settling. */
enum {E16_PRE=1,E16_POST=2,E16_I=4,E16_ENERGY=8,E16_CAP=16,
      E16_PRE_EST=32,E16_POST_EST=64,E16_I_GAIN=128,E16_RISING_V=256,E16_SHORT=512};
typedef struct {uint16_t raw_i,raw_pre,raw_post,raw_col,pre_dv,post_dv,i_da,flags;uint32_t energy_mj;} E16Measure;
static inline E16Measure e16_measure(const E13Config *c,uint16_t pre,uint16_t post,
    uint16_t peak,uint16_t col,uint32_t n,bool cap_ok){
    E16Measure r={.raw_i=peak,.raw_pre=pre,.raw_post=post,.raw_col=col};
    uint32_t mv;
    if(n<25u)r.flags|=E16_SHORT;
    if(cap_ok&&c->cap>=1u&&c->cap<=60000u)r.flags|=E16_CAP;
    if(c->mask&1u){
        if(e13_scale(&c->fit[0],1000u*pre,&mv)){
            r.flags|=E16_PRE;r.pre_dv=(uint16_t)((mv+50u)/100u);
            if(1000u*pre>c->fit[0].p[c->fit[0].n-1u].raw)r.flags|=E16_PRE_EST;
        }
        if(e13_scale(&c->fit[0],1000u*post,&mv)){
            r.flags|=E16_POST;r.post_dv=(uint16_t)((mv+50u)/100u);
            if(1000u*post>c->fit[0].p[c->fit[0].n-1u].raw)r.flags|=E16_POST_EST;
        }
    }
    if(n&&peak<4095u&&(c->mask&2u)){
        r.flags|=E16_I;r.i_da=(uint16_t)((e15_current_ma(1000u*peak,c->izero,c->ihigh,c->iref)+50u)/100u);
        if(c->iref)r.flags|=E16_I_GAIN;
    }
    if((r.flags&(E16_PRE|E16_POST))==(E16_PRE|E16_POST)&&r.post_dv>r.pre_dv)r.flags|=E16_RISING_V;
    const uint16_t required=E16_PRE|E16_POST|E16_CAP;
    if(n&&(r.flags&(required|E16_PRE_EST|E16_POST_EST))==required){
        /* Only a one-code rise from the observed calibrated zero floor.
         * The combined ENERGY + RISING_V flags mean a display-only zero.
         * Do not generalize this to nonzero voltage or larger rises. */
        if(r.flags&E16_RISING_V){
            if(pre==0u&&post==1u&&r.pre_dv==0u&&r.post_dv<=3u)r.flags|=E16_ENERGY;
            return r;
        }
        uint32_t diff=(uint32_t)r.pre_dv*r.pre_dv-(uint32_t)r.post_dv*r.post_dv;
        r.energy_mj=(uint32_t)(((uint64_t)c->cap*diff+100000u)/200000u);
        r.flags|=E16_ENERGY;
    }
    return r;
}
static inline bool e32_energy_uncertain(const E16Measure *m){
    return (m->flags&(E16_ENERGY|E16_RISING_V))==(E16_ENERGY|E16_RISING_V);
}
static inline bool e32_energy_protection_valid(const E16Measure *m){
    return (m->flags&(E16_ENERGY|E16_RISING_V))==E16_ENERGY;
}
/* Non-overlapping 1 s scan-domain windows. Assign each complete pulse
 * to its falling boundary, not its start. Incomplete/invalid windows
 * have an explicit invalid flag and value zero, not an apparent zero W. */
#define E16_WINDOW_SCANS 500000u
typedef struct {uint32_t start,end,count,bad,done_count,done_bad,power_dw,valid,ready;uint64_t sum_mj;} E16Window;
static inline void e16_advance(E16Window *w,uint32_t boundary){
    while((uint32_t)(boundary-w->start)>=E16_WINDOW_SCANS){
        w->start+=E16_WINDOW_SCANS;w->end=w->start;
        w->done_count=w->count;w->done_bad=w->bad;
        w->valid=w->bad==0;w->power_dw=w->valid?(uint32_t)((w->sum_mj+50u)/100u):0;
        w->count=w->bad=0;w->sum_mj=0;w->ready=1;
    }
}
static inline void e16_add_pulse(E16Window *w,uint32_t edge,const E16Measure *m){
    e16_advance(w,edge);++w->count;
    if(m->flags&E16_ENERGY)w->sum_mj+=m->energy_mj;else ++w->bad;
}
#endif

