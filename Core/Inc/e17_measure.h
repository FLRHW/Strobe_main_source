#ifndef E17_MEASURE_H
#define E17_MEASURE_H
#include "e16_measure.h"
#include "e03_sync.h"
/* Diagnostic only: no limit or actuation logic. 500k complete scans/s.
 * Piecewise calibration compiled at boot to Q16 decivolts/deciamps.
 * Only within calibrated ADC range. No per-scan divide or 64-bit scale. */
#define E17_HIST 4u
#define E17_RING 320u
#define E17_Q 16u
#define E17_ONE (1u<<E17_Q)
#define E17_INVALID 65535u
enum {E17_IV=1,E17_PRED=2,E17_SHORT=4,E17_NEG=8,E17_POWER=16,
      E17_READY=32,E17_NOMINAL=64,E17_NEXT=128};
typedef struct {uint32_t lo,hi,base,slope;} E17Segment;
typedef struct {E17Segment s[11];uint8_t bin[256];uint16_t lut[1025],knot[11][4];uint32_t knot_n,n,hi;} E17Scale;
typedef struct {E17Scale voltage[2];uint32_t i_start,i_base,i_slope,valid,nominal,current_valid;} E17Scales;
static inline void e17_prepare_segments(E17Scale *s,const E13Fit *f){
    *s=(E17Scale){0};
    if(f->n<2||!f->gain)return;
    s->hi=f->p[f->n-1u].raw/1000u;
    if(s->hi>4094u)s->hi=4094u;
    uint32_t lo=0,hi=f->p[0].raw/1000u;
    s->s[s->n++]=(E17Segment){lo,hi,0,0};lo=hi+1u;
    for(unsigned j=1;j<f->n;++j){
        E13Point a=f->p[j-1u],b=f->p[j];
        hi=b.raw/1000u;if(hi>s->hi)hi=s->hi;
        if(lo>hi)continue;
        uint64_t den=(uint64_t)(b.raw-a.raw)*100u;
        uint64_t dv=(uint64_t)(b.mv-a.mv)*E17_ONE;
        uint32_t base=(uint32_t)(((uint64_t)a.mv*E17_ONE+50u)/100u+
            (dv*(lo*1000u-a.raw)+den/2u)/den);
        uint32_t slope=hi==lo?0u:(uint32_t)((dv*1000u+den/2u)/den);
        s->s[s->n++]=(E17Segment){lo,hi,base,slope};lo=hi+1u;
    }
    unsigned j=0;
    for(unsigned k=0;k<256u;++k){
        while(j+1<s->n&&k*16u>s->s[j].hi)++j;
        s->bin[k]=(uint8_t)j;
    }
}
static inline uint16_t e17_voltage_segment(const E17Scale *s,uint32_t raw){
    if(raw>s->hi||!s->n)return E17_INVALID;
    unsigned j=s->bin[raw>>4];
    while(raw>s->s[j].hi)++j;
    const E17Segment *p=&s->s[j];
    return (uint16_t)((p->base+(raw-p->lo)*p->slope+E17_ONE/2u)>>E17_Q);
}
/* 4-count table cells. Interpolate only within one affine segment.
 * Cells crossing knots use four precomputed exact Q16 results.
 * At most one tagged cell per segment end; no search in hot path. */
#define E17_LUT_TAG 0x8000u
static inline void e17_prepare_voltage(E17Scale *s,const E13Fit *f){
    e17_prepare_segments(s,f);
    for(unsigned k=0;k<=1024u;++k){
        uint32_t raw=k*4u;
        uint16_t v=e17_voltage_segment(s,raw);
        if(v==E17_INVALID){s->lut[k]=E17_LUT_TAG|15u;continue;}
        unsigned j=s->bin[raw>>4];
        while(raw>s->s[j].hi)++j;
        s->lut[k]=v;
        if(raw+4u>s->s[j].hi){
            unsigned idx=s->knot_n++;
            if(idx>=11u){s->n=0;return;} /* defensive: impossible with <=11 segments */
            s->lut[k]=(uint16_t)(E17_LUT_TAG|idx);
            for(unsigned r=0;r<4u;++r)s->knot[idx][r]=e17_voltage_segment(s,raw+r);
        }
    }
}
static inline uint16_t e17_voltage(const E17Scale *s,uint32_t raw){
    if(raw>s->hi||!s->n)return E17_INVALID;
    uint32_t k=raw>>2,a=s->lut[k],r=raw&3u;
    if(a&E17_LUT_TAG)return s->knot[a&15u][r];
    uint32_t b=s->lut[k+1u];
    if(b&E17_LUT_TAG)b=s->knot[b&15u][0];
    return (uint16_t)((a*(4u-r)+b*r+2u)>>2);
}
static inline void e17_prepare(E17Scales *s,const E13Config *c){
    *s=(E17Scales){0};s->nominal=c->iref==0;
    if(c->mask&1u)e17_prepare_voltage(&s->voltage[0],&c->fit[0]);
    if(c->mask&4u)e17_prepare_voltage(&s->voltage[1],&c->fit[1]);
    if(!(c->mask&2u))return;
    s->i_start=c->izero/1000u+1u;
    uint64_t den=c->iref?(uint64_t)(c->ihigh-c->izero)*100u:273u*100u;
    uint64_t num=(uint64_t)(c->iref?c->iref:44u)*E17_ONE;
    s->i_base=(uint32_t)((num*(s->i_start*1000u-c->izero)+den/2u)/den);
    s->i_slope=(uint32_t)((num*1000u+den/2u)/den);s->current_valid=1;s->valid=s->voltage[0].n&&s->voltage[1].n;
}
static inline uint16_t e17_current(const E17Scales *s,uint32_t raw){
    if(raw>=4095u)return E17_INVALID;
    if(raw<s->i_start)return 0;
    return (uint16_t)((s->i_base+(raw-s->i_start)*s->i_slope+E17_ONE/2u)>>E17_Q);
}
typedef struct {int64_t sum;uint32_t n,bad,neg;uint16_t vce_peak;bool vce_seen,vce_bad;} E17Integral;
/* Display-only estimate: nominal parallel 10 mOhm emitter shunt.
 * Input units dV/dA, hence emitter dV = current dA / 100.
 * Never use this estimator for the ADC watchdog or lamp-energy integral.
 * Paired scan samples, not separately maximised channels. */
static inline uint16_t e33_vce(uint16_t col,uint16_t cur){
    uint32_t emitter=(cur+50u)/100u;
    return col>emitter?(uint16_t)(col-emitter):0u;
}
static inline void e33_integrate(E17Integral *a,const E17Scales *s,uint16_t (*v)[3],uint32_t n,uint32_t skip){
    if(!s->current_valid||!s->voltage[1].n){a->bad+=n;return;}
    int64_t sum=a->sum;uint32_t bad=a->bad,neg=a->neg;
    uint16_t peak=a->vce_peak;bool seen=a->vce_seen,invalid=a->vce_bad;
    for(uint32_t k=0;k<n;++k){
        uint16_t col=e17_voltage(&s->voltage[1],v[k][2]);
        uint16_t cur=e17_current(s,v[k][1]);
        bool pair=col!=E17_INVALID&&cur!=E17_INVALID;
        if(k>=skip){
            if(pair){uint16_t ce=e33_vce(col,cur);if(ce>peak)peak=ce;seen=true;}
            else invalid=true;
        }
        if(!s->valid){++bad;continue;}
        uint16_t bus=e17_voltage(&s->voltage[0],v[k][0]);
        if(bus==E17_INVALID||!pair){++bad;continue;}
        int32_t p=((int32_t)bus-col)*(int32_t)cur;
        if(p<0)++neg;
        sum+=p;
    }
    a->sum=sum;a->bad=bad;a->neg=neg;if(s->valid)a->n+=n;
    a->vce_peak=peak;a->vce_seen=seen;a->vce_bad=invalid;
}
static inline void e17_integrate(E17Integral *a,const E17Scales *s,uint16_t (*v)[3],uint32_t n){
    e33_integrate(a,s,v,n,n);
}
static inline bool e17_integral_mj(const E17Integral *a,uint32_t *mj){
    *mj=0;if(!a->n||a->bad||a->sum<0)return false;
    *mj=(uint32_t)(((uint64_t)a->sum+25000u)/50000u);return true;
}
typedef struct {uint16_t v[E17_HIST];uint32_t n,pos,sum;} E17History;
static inline void e17_residual(E17History *h,uint16_t dv){
    if(h->n==E17_HIST)h->sum-=h->v[h->pos];else ++h->n;
    h->v[h->pos]=dv;h->sum+=dv;h->pos=(h->pos+1u)%E17_HIST;
}
static inline uint32_t e17_mean(const E17History *h){return h->n?(h->sum+h->n/2u)/h->n:0;}
static inline bool e17_predict_mean(uint32_t post,uint32_t cap,uint32_t bus,uint32_t *mj){
    *mj=0;
    if(!cap||cap>60000u||bus>10000u||post>bus)return false;
    *mj=(uint32_t)(((uint64_t)cap*(bus*bus-post*post)+100000u)/200000u);return true;
}
static inline bool e17_predict(const E17History *h,uint32_t cap,uint32_t bus,uint32_t *mj){
    if(!h->n){*mj=0;return false;}
    return e17_predict_mean(e17_mean(h),cap,bus,mj);
}
/* Frequency is centihertz. 1 s or two nominal periods, whichever longer.
 * Actual edge timestamps populate a trailing scan-domain window. */
enum {E33_NEXT_OK,E33_NEXT_CONTEXT,E33_NEXT_BUSY,E33_NEXT_NO_HISTORY,E33_NEXT_BUS,E33_NEXT_RESIDUAL};
static inline uint32_t e33_next_reason(bool context,bool idle,bool history,bool have_residual,bool bus_valid,bool predicted){
    if(!context)return E33_NEXT_CONTEXT;
    if(!idle||!history)return E33_NEXT_BUSY;
    if(!have_residual)return E33_NEXT_NO_HISTORY;
    if(!bus_valid)return E33_NEXT_BUS;
    return predicted?E33_NEXT_OK:E33_NEXT_RESIDUAL;
}
/* E35 display-only off-span snapshot. Capture from the already classified
 * delayed half, not live GPIO state at telemetry time. Exclude four scans
 * after the span start and three before its end; these exceed the edge
 * guards even when the span begins/ends at an actual transition.
 * No protection decision consumes this record. */
typedef struct {uint32_t scan,epoch;uint16_t raw,post;bool present;} E35Next;
static inline bool e35_off_sample(uint32_t first,uint32_t end,uint32_t *scan){
    if(end-first<8u)return false;
    *scan=end-3u;return true;
}
static inline void e35_next_capture(E35Next *s,const E17History *h,uint32_t epoch,uint32_t scan,uint16_t raw){
    if(!h->n){s->present=false;return;}
    *s=(E35Next){.scan=scan,.epoch=epoch,.raw=raw,.post=(uint16_t)e17_mean(h),.present=true};
}
static inline uint32_t e35_next_value(const E35Next *s,const E13Fit *fit,uint32_t cap,
                                     uint32_t epoch,uint32_t frontier,uint32_t width_us,
                                     bool context,bool history,uint32_t *mj){
    *mj=0;
    if(!context)return E33_NEXT_CONTEXT;
    if(!history)return E33_NEXT_NO_HISTORY;
    /* Max expected on interval plus 4 delayed half blocks (2.048 ms).
     * Unsigned scan subtraction works across UINT32 rollover. */
    uint32_t max_age=(width_us+1u)/2u+4u*SYNC_HALF;
    if(!s->present||s->epoch!=epoch||frontier-s->scan>max_age)return E33_NEXT_BUSY;
    uint32_t raw=(uint32_t)s->raw*1000u,mv;
    if(fit->n<2u||fit->n>E13_POINTS||raw>fit->p[fit->n-1u].raw||!e13_scale(fit,raw,&mv))
        return E33_NEXT_BUS;
    return e17_predict_mean(s->post,cap,(mv+50u)/100u,mj)?E33_NEXT_OK:E33_NEXT_RESIDUAL;
}
static inline uint32_t e17_window(uint32_t chz){
    if(chz<5u||chz>29999u)return 0;
    return chz>=200u?500000u:(100000000u+chz-1u)/chz;
}
typedef struct {uint32_t edge,mj,lamp_mj;uint8_t bad,lamp_bad,uncertain;} E17Event;
typedef struct {
    E17Event q[E17_RING];uint64_t sum,lamp_sum;
    uint32_t duration,start,end,head,n,bad,lamp_bad,ready,overflow,uncertain;
} E17Rolling;
static inline void e17_reset(E17Rolling *w,uint32_t now,uint32_t duration){
    w->sum=w->lamp_sum=0;w->duration=duration;w->start=w->end=now;w->head=w->n=w->bad=w->lamp_bad=w->ready=w->overflow=w->uncertain=0;
}
static inline void e17_roll(E17Rolling *w,uint32_t end){
    if(!w->duration)return;
    w->end=end;if(end-w->start>=w->duration)w->ready=1;
    while(w->n&&end-w->q[w->head].edge>=w->duration){
        E17Event *p=&w->q[w->head];w->sum-=p->mj;w->bad-=p->bad;w->lamp_sum-=p->lamp_mj;w->lamp_bad-=p->lamp_bad;w->uncertain-=p->uncertain;
        if(++w->head==E17_RING)w->head=0;
        --w->n;
    }
}
static inline void e17_push(E17Rolling *w,uint32_t edge,const E16Measure *m,bool lamp_valid,uint32_t lamp_mj){
    if(!w->duration)return;
    e17_roll(w,edge);
    if(w->n==E17_RING){w->overflow=1;return;}
    unsigned pos=w->head+w->n;if(pos>=E17_RING)pos-=E17_RING;
    uint8_t bad=(m->flags&E16_ENERGY)==0;
    w->q[pos]=(E17Event){edge,bad?0u:m->energy_mj,lamp_valid?lamp_mj:0u,bad,!lamp_valid,e32_energy_uncertain(m)};
    w->sum+=w->q[pos].mj;w->bad+=bad;w->lamp_sum+=w->q[pos].lamp_mj;w->lamp_bad+=!lamp_valid;w->uncertain+=w->q[pos].uncertain;++w->n;
}
static inline bool e32_power_protection_valid(const E17Rolling *w){
    return w->duration&&w->ready&&!w->bad&&!w->overflow&&!w->uncertain;
}
/* E40 diagnostic-only reasons, transmitted in unused high bits of op26.
 * Do not use these classifications as protection inputs. */
enum {E40_VALID,E40_CONTEXT,E40_WARMUP,E40_BAD_SAMPLE,E40_OVERFLOW,
      E40_EPOCH,E40_COUNT,E40_NEGATIVE,E40_EMPTY};
static inline uint32_t e40_power_reason(bool context,const E17Rolling *w,bool lamp){
    if(!context||!w->duration)return E40_CONTEXT;
    if(!w->ready)return E40_WARMUP;
    if(w->overflow)return E40_OVERFLOW;
    if(lamp?w->lamp_bad:w->bad)return E40_BAD_SAMPLE;
    return E40_VALID;
}
static inline uint32_t e40_iv_reason(const E17Integral *a,uint32_t n,bool same){
    if(!same)return E40_EPOCH;
    if(n!=a->n)return E40_COUNT;
    if(!a->n)return E40_EMPTY;
    if(a->bad)return E40_BAD_SAMPLE;
    if(a->sum<0)return E40_NEGATIVE;
    return E40_VALID;
}
static inline uint32_t e17_power(const E17Rolling *w){
    if(!w->duration||!w->ready||w->bad||w->overflow)return 0;
    /* mJ / (scans / 500000) -> 0.1 W */
    return (uint32_t)((w->sum*5000u+w->duration/2u)/w->duration);
}
static inline uint32_t e18_lamp_power(const E17Rolling *w){
    if(!w->duration||!w->ready||w->lamp_bad||w->overflow)return 0;
    uint64_t power=(w->lamp_sum*5000u+w->duration/2u)/w->duration;
    return power>UINT32_MAX?UINT32_MAX:(uint32_t)power;
}
#endif

