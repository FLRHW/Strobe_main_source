/* Host-only engineering-unit numerical regression. The calibration knots are
 * from E40 board report 2026-12-29; the pulse waveforms are synthetic.
 * Reference arithmetic is in SI double precision, independent of fixed-point
 * implementation. Accuracy of actual sensors, timing and protection hardware
 * is not established by this test. */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "e17_measure.h"
#include "e25_limits.h"

static const E13Point bus_points[] = {
    {0,0},{648250,164900},{789438,200700},{1049813,266500},
    {1317438,333400},{1533688,387200},{1788625,450700},
    {2035625,511900},{2579625,646000},{3210250,801000}
};
static const E13Point col_points[] = {
    {0,0},{650625,164900},{792438,200700},{1054188,266500},
    {1323063,333400},{1540438,387200},{1796438,450700},
    {2044625,511900},{2591250,646000},{3225188,801000}
};
static E13Config config(void) {
    E13Config c = {.cap=5, .mask=7, .generation=2};
    c.fit[0].n=c.fit[1].n=10;
    memcpy(c.fit[0].p,bus_points,sizeof bus_points);
    memcpy(c.fit[1].p,col_points,sizeof col_points);
    assert(e13_fit(&c.fit[0]) && e13_fit(&c.fit[1]));
    assert(c.fit[0].gain==263177 && c.fit[1].gain==262005);
    return c;
}
static double voltage(const E13Point *points, unsigned raw) {
    const double x=raw*1000.0;
    for (unsigned j=1;j<10;++j) {
        if (x<=points[j].raw) {
            const double f=(x-points[j-1].raw)/(points[j].raw-points[j-1].raw);
            return (points[j-1].mv + f*(points[j].mv-points[j-1].mv))/1000.0;
        }
    }
    assert(!"reference input out of calibrated range");
    return 0;
}
static double current(unsigned raw) {
    /* 3.3 V, 12-bit ADC, divider 2:1, nominal 10 milliohm shunt. */
    return raw*3.3/4095.0*2.0/0.01;
}
static void close_enough(const char *name,double actual,double expected,double tolerance) {
    if (fabs(actual-expected)>tolerance) {
        fprintf(stderr,"%s: actual %.9f, expected %.9f, bound %.9f\n",
                name,actual,expected,tolerance);
        assert(!"numerical reference mismatch");
    }
}
static void scales(const E17Scales *s) {
    double mv=0, ma=0;
    for (unsigned channel=0;channel<2;++channel) {
        const E13Point *p=channel?col_points:bus_points;
        unsigned max=p[9].raw/1000u;
        for (unsigned raw=0;raw<=max;++raw) {
            double error=fabs(e17_voltage(&s->voltage[channel],raw)/10.0-voltage(p,raw));
            if(error>mv)mv=error;
            /* Two 0.1 V roundings plus worst-case Q16 slope approximation. */
            close_enough("voltage scale",e17_voltage(&s->voltage[channel],raw)/10.0,
                         voltage(p,raw),0.104);
        }
        assert(e17_voltage(&s->voltage[channel],max+1)==E17_INVALID);
    }
    for(unsigned raw=0;raw<4095;++raw) {
        double error=fabs(e17_current(s,raw)/10.0-current(raw));
        if(error>ma)ma=error;
        close_enough("current scale",e17_current(s,raw)/10.0,current(raw),0.054);
    }
    assert(e17_current(s,4095)==E17_INVALID);
    printf("exhaustive scale: max voltage error %.6f V, current %.6f A\n",mv,ma);
}
/* Independent ideal cap energy in J. Both voltage endpoints rounded to
 * decivolts in production, plus millijoule result rounding. */
static void cap_reference(E13Config c,unsigned pre,unsigned post,unsigned n) {
    E16Measure m=e16_measure(&c,pre,post,3100,20,n,true);
    assert(e32_energy_protection_valid(&m));
    const double v0=voltage(bus_points,pre),v1=voltage(bus_points,post);
    const double farads=c.cap*1e-6;
    const double ej=0.5*farads*(v0*v0-v1*v1);
    const double dv=.0505; /* mV then dV rounding */
    const double bound=.5*farads*(2*dv*(v0+v1)+2*dv*dv)+.0005;
    close_enough("cap energy J",m.energy_mj/1000.0,ej,bound+1e-9);
}
/* Vary voltage/current during each synthetic pulse. Independently integrate
 * sample power in watts over the ideal 2 us interval. Bound propagated
 * ADC-scale approximation and result rounding instead of imposing an
 * arbitrary percentage at very low energies. */
static uint32_t lamp_reference(const E17Scales *s,unsigned n,unsigned hi_i) {
    E17Integral a={0};
    double joules=0,bound=.0005;
    unsigned count=0;
    while(count<n) {
        uint16_t rows[256][3];
        unsigned kmax=n-count<256?n-count:256;
        for (unsigned k=0;k<kmax;++k) {
            unsigned i=count+k;
            unsigned bus=3100u-(unsigned)((uint64_t)900*i/n);
            unsigned col=8u+(i%11u);
            unsigned cur=hi_i/2u+(unsigned)((uint64_t)(hi_i-hi_i/2u)*i/n);
            rows[k][0]=(uint16_t)bus; rows[k][1]=(uint16_t)cur; rows[k][2]=(uint16_t)col;
            double v=voltage(bus_points,bus)-voltage(col_points,col),amps=current(cur);
            joules+=v*amps*2e-6;
            /* Two voltage scales each <=0.104 V; current <=0.054 A. */
            bound+=(.208*amps+.054*fabs(v)+.208*.054)*2e-6;
        }
        e17_integrate(&a,s,rows,kmax);
        count+=kmax;
    }
    uint32_t mj;
    assert(a.n==n && !a.bad && e17_integral_mj(&a,&mj));
    close_enough("lamp energy J",mj/1000.,joules,bound+1e-9);
    printf("lamp %u us, ideal %.6f J, reported %.3f J (bound %.6f J)\n",
           n*2,joules,mj/1000.,bound);
    return mj;
}
/* Independent trailing window via an unbounded-in-time reference timeline
 * (64-bit offsets) and re-summing events, not the production queue. */
typedef struct {uint64_t t; uint32_t cap,lamp; bool cap_ok,lamp_ok;} Event;
static void check_power(E17Rolling *w,const Event *events,unsigned n,uint64_t now,
                        uint32_t base,uint32_t duration) {
    e17_roll(w,base+(uint32_t)now);
    uint64_t c=0,l=0; unsigned count=0,cb=0,lb=0;
    for(unsigned j=0;j<n;++j) {
        if(events[j].t>now || now-events[j].t>=duration)continue;
        ++count; cb+=!events[j].cap_ok; lb+=!events[j].lamp_ok;
        c+=events[j].cap_ok?events[j].cap:0;
        l+=events[j].lamp_ok?events[j].lamp:0;
    }
    bool ready=now>=duration;
    assert(w->n==count && w->ready==ready && w->bad==cb && w->lamp_bad==lb);
    assert(w->sum==c && w->lamp_sum==l && !w->overflow);
    assert(e32_power_protection_valid(w)==(ready&&!cb));
    double seconds=duration/500000.0;
    double cap_w=(ready&&!cb)?c/1000.0/seconds:0;
    double lamp_w=(ready&&!lb)?l/1000.0/seconds:0;
    close_enough("rolling cap W",e17_power(w)/10.0,cap_w,.0500001);
    close_enough("rolling lamp W",e18_lamp_power(w)/10.0,lamp_w,.0500001);
}
static void rolling(unsigned chz,uint32_t base,uint32_t lamp) {
    uint32_t duration=e17_window(chz);
    uint32_t expected=chz>=200?500000u:(100000000u+chz-1)/chz;
    assert(duration==expected);
    E17Rolling w={0}; e17_reset(&w,base,duration);
    Event events[1000]={0};
    unsigned n=0;
    check_power(&w,events,n,0,base,duration);
    for(unsigned i=1;;++i) {
        uint64_t t=50000000ULL*i/chz; /* fractional period, no cumulative drift */
        if(t>3ULL*duration)break;
        assert(n<sizeof events/sizeof events[0]);
        check_power(&w,events,n,t-1,base,duration);
        Event ev={t,600u+(i%7)*100u,lamp+(i%5)*100u,i%17!=0,i%23!=0};
        events[n++]=ev;
        E16Measure m={.flags=ev.cap_ok?E16_ENERGY:0,.energy_mj=ev.cap};
        e17_push(&w,base+(uint32_t)t,&m,ev.lamp_ok,ev.lamp);
        check_power(&w,events,n,t,base,duration);
    }
    check_power(&w,events,n,4ULL*duration,base,duration);
    assert(!w.n && e17_power(&w)==0 && e18_lamp_power(&w)==0);
}
/* Independent expected reactions, not derived from firmware comparison.
 * Threshold equal is clear; exceeding either value trips only DISARM.
 * Missing after a completed pulse/full window trips DISARM unless a
 * known exceeding estimate already defines the violation. */
static void reactions(void) {
    const E23Value equal={10000,true},high={10001,true},low={9999,true},missing={0,false};
    for(unsigned policy=0;policy<4;++policy) {
        E25Settings x={10000,10000,policy,0,0}; E25Runtime r={0};
        e25_epoch(&r,x); e25_prediction(&r,x,missing);
        e25_power(&r,x,true,missing,missing); assert(!e25_trip(&r,x));
        e25_pulse(&r,x,equal,low); assert(!e25_trip(&r,x));
        e25_pulse(&r,x,equal,high);
        assert((r.limit.active&E23_ENERGY) && e25_trip(&r,x)==(policy&1?E23_ENERGY:0));
        e25_pulse(&r,x,high,missing);
        assert((r.limit.active&E23_ENERGY) && !r.invalid_active);
        e25_pulse(&r,x,low,missing);
        assert((r.invalid_active&E23_ENERGY) && e25_trip(&r,x)==(policy&1?E23_ENERGY:0));
        e25_pulse(&r,x,low,low); assert(!e25_trip(&r,x));
        e25_power(&r,x,false,high,high); assert(!e25_trip(&r,x));
        e25_power(&r,x,true,high,equal);
        assert((r.limit.active&E23_POWER) && e25_trip(&r,x)==(policy&2?E23_POWER:0));
        e25_power(&r,x,true,low,missing); assert(e25_trip(&r,x)==(policy&2?E23_POWER:0));
        e25_power(&r,x,true,equal,equal); assert(!e25_trip(&r,x));
        e25_prediction(&r,x,high); assert(e25_trip(&r,x)==(policy&1?E23_PRED_ENERGY:0));
        e25_epoch(&r,x); assert(!e25_trip(&r,x));
    }
}
/* Feed actual numerical calculation results to the real policy, with
 * thresholds chosen independently from the reference waveform. */
static void measured_chain(E13Config c,uint32_t lamp_mj) {
    assert(lamp_mj>24000 && lamp_mj<25000); /* independent 100 us reference */
    for(unsigned which=0;which<2;++which) {
        c.cap=which?400:5;
        E16Measure m=e16_measure(&c,3100,2400,3100,20,50,true);
        assert(e32_energy_protection_valid(&m));
        uint32_t threshold=which?30000:10000;
        /* First case: only lamp exceeds. Second case: only capacitor exceeds. */
        assert(which ? m.energy_mj>threshold && lamp_mj<threshold :
                       m.energy_mj<threshold && lamp_mj>threshold);
        for(unsigned disarm=0;disarm<2;++disarm) {
            E25Settings x={threshold,threshold/100u,disarm?3u:0u,0,0};
            E25Runtime r={0}; e25_epoch(&r,x);
            e25_pulse(&r,x,(E23Value){m.energy_mj,true},(E23Value){lamp_mj,true});
            assert((r.limit.active&E23_ENERGY) && e25_trip(&r,x)==(disarm?E23_ENERGY:0));
            E17Rolling w={0};e17_reset(&w,0,500000);
            e17_push(&w,1,&m,true,lamp_mj);
            e25_power(&r,x,w.ready,(E23Value){e17_power(&w),false},(E23Value){e18_lamp_power(&w),false});
            assert(!(r.limit.active&E23_POWER));
            e17_roll(&w,500000);
            assert(e32_power_protection_valid(&w)&&!w.lamp_bad);
            e25_power(&r,x,w.ready,(E23Value){e17_power(&w),true},(E23Value){e18_lamp_power(&w),true});
            assert((r.limit.active&E23_POWER) && e25_trip(&r,x)==(disarm?(E23_ENERGY|E23_POWER):0));
        }
    }
}
static void next_energy(void) {
    E17History h={0}; uint32_t mj=0;
    assert(!e17_predict(&h,400,8000,&mj));
    /* most recent four residuals are 350,400,450,500 V */
    const unsigned post[]={1000,3500,4000,4500,5000};
    for(unsigned i=0;i<5;i++)e17_residual(&h,post[i]);
    assert(e17_predict(&h,400,8000,&mj));
    close_enough("NEXT E J",mj/1000.,.5*400e-6*(800.*800.-425.*425.),.0005);
    assert(!e17_predict(&h,400,4000,&mj));
}
int main(void) {
    E13Config c=config(); E17Scales s; e17_prepare(&s,&c); assert(s.valid);
    scales(&s);
    for(unsigned cap=0;cap<3;++cap) {
        c.cap=(unsigned[]){5,400,60000}[cap];
        cap_reference(c,3100,2400,50); cap_reference(c,3000,2990,5);
        cap_reference(c,1000,1000,10);cap_reference(c,3210,0,100);
    }
    uint32_t lamp=lamp_reference(&s,50,3100); /* 100 us */
    lamp_reference(&s,5,3100); /* 10 us */
    lamp_reference(&s,1000,1000); /* 2 ms */
    lamp_reference(&s,200000,80); /* 400 ms */
    uint16_t invalid[][3]={{3000,4095,10}};
    E17Integral a={0}; uint32_t mj;
    e17_integrate(&a,&s,invalid,1); assert(!e17_integral_mj(&a,&mj));
    unsigned rates[]={5,100,500,20000,29999};
    for(unsigned i=0;i<sizeof rates/sizeof *rates;++i) {
        rolling(rates[i],0,lamp); rolling(rates[i],UINT32_MAX-100,lamp);
    }
    next_energy();reactions();measured_chain(c,lamp);
    puts("E40 physical-unit numerical references PASS (synthetic waveforms, no hardware)");
}
