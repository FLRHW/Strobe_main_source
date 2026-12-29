#ifndef E41_TAIL_H
#define E41_TAIL_H
#include "e17_measure.h"
/* The falling measurement boundary is two scans BEFORE the edge anchor.
 * Look ahead only in the already copied mirror. Maximum 100 us after
 * that anchor; caller clips to the next rising guard and mirror frontier.
 * Never change pulse generation, collector blanking or AWD reactions. */
#define E41_TAIL_SCANS 52u
#define E41_LOW_DA 5u
#define E41_LOW_N 3u
typedef struct {uint32_t n;uint16_t post,peak;bool tail_ok,post_ok;} E41Tail;
static inline uint16_t e41_median3(uint16_t a,uint16_t b,uint16_t c){
    if(a>b){uint16_t t=a;a=b;b=t;}
    if(b>c)b=c;
    return a>b?a:b;
}
static inline E41Tail e41_tail(E17Integral *iv,const E17Scales *s,
    uint16_t (*rows)[3],uint32_t mask,uint32_t start,uint32_t count,uint16_t peak){
    E41Tail r={.peak=peak,.post=4095u};
    uint32_t low=0,stop=count;
    if(count>E41_TAIL_SCANS)count=E41_TAIL_SCANS;
    stop=count;
    bool current_ok=s->current_valid;
    for(uint32_t i=0;i<count;++i){
        uint16_t *v=rows[(start+i)&mask];
        if(!r.tail_ok){
            uint16_t cur=current_ok?e17_current(s,v[1]):E17_INVALID;
            if(cur==E17_INVALID)current_ok=false;
            if(i>=2u&&cur<=E41_LOW_DA&&current_ok){
                if(++low==E41_LOW_N){stop=i+1u-E41_LOW_N;r.tail_ok=true;}
            }else low=0;
        }
        /* Stable local minimum: reject isolated narrow negative spikes.
         * BUS POST is independent of current-calibration availability. */
        if(i>=5u){
            uint16_t a=rows[(start+i-2u)&mask][0],b=rows[(start+i-1u)&mask][0],c=v[0];
            if(a<4095u&&b<4095u&&c<4095u){
                uint16_t m=e41_median3(a,b,c);
                if(m<r.post){r.post=m;r.post_ok=true;}
            }
        }
    }
    /* Do not publish a truncated integral as a complete measurement. */
    if(!r.tail_ok){++iv->bad;return r;}
    r.n=stop;
    for(uint32_t i=0;i<stop;++i){
        uint16_t raw=rows[(start+i)&mask][1];
        if(raw>r.peak)r.peak=raw;
    }
    /* Existing integrator, with VCE sampling disabled for the tail. */
    uint32_t first=(mask+1u)-(start&mask);
    if(first>stop)first=stop;
    if(first)e17_integrate(iv,s,&rows[start&mask],first);
    if(stop>first)e17_integrate(iv,s,rows,stop-first);
    return r;
}
#endif
