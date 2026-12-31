#!/usr/bin/env python3
"""Replay the actual E04B work_block body against the E04 sample loop."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "Core/Src/main.c").read_text()
start = source.index('static __attribute__((optimize("O2"),noinline)) void work_block(')
# The function ends at its first unindented closing brace. Do not pull
# subsequent hardware-dependent helpers into the native replay harness.
stop = source.index("\n}\n", start) + 2
body = source[start:stop]

harness = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "e03_sync.h"
#include "e04_load.h"
#include "e13_live.h"
#include "e16_measure.h"
#include "e17_measure.h"
#include "e29_collector.h"
static E10Control ctl={.peer=1};

#define __DMB() ((void)0)
typedef struct {uint32_t boundary;uint8_t rising,col;uint16_t trip_raw;} EdgeEvent;
static EdgeEvent edge_queue[E04_EDGE_CAP];
static uint32_t edge_head,edge_tail, pulse_active,next_wave,wave_step;
static uint16_t mirror[SYNC_MIRROR][3];
static E04Pulse pulse;
static E25Runtime limits;
static struct {E25Settings settings;} limit_store;
static uint32_t col_peak_blanked,col_n_blanked,pulse_col_result;
static uint32_t pulse_first_scan;
static uint16_t pulse_pre;
static uint32_t pulse_config,pulse_accepted;
static struct {uint32_t pending,configured_id;} shadow={0,1};
static struct {uint32_t accepted;} timing={1};
static E16Window energy_window;
static E17Rolling rolling;
static E17Scales iv_scale;
static E17Integral iv_pulse;
static uint32_t e17_pulse_epoch,e17_history_epoch;
static void e17_context(uint32_t base){(void)base;}
/* This replay exercises classification with protection OFF; E25 policy and
 * journal have their own native tests. */
static void limit_power(void){}
static void limit_next_energy(void){}
static const uint32_t boundaries[]={3,5,25,27,256,512,515,1024,1025,1536,1600,1602,1700,3000};
static uint32_t replay_origin,replay_offset,off_samples;
static void e35_capture_off(uint32_t scan){
    assert(!pulse_active);
    uint32_t i=scan-replay_origin;
    for(unsigned j=0;j<sizeof boundaries/sizeof boundaries[0];j+=2u){
        uint32_t rise=boundaries[j]+replay_offset,fall=boundaries[j+1u]+replay_offset;
        assert(i<rise-2u||i>=fall+4u);
    }
    ++off_samples;
}
static void capture_on_edge(EdgeEvent e){(void)e;}
static struct {uint32_t edge_order_bad; uint64_t sum_current,sum_raw_product;} work;

typedef struct {
    uint32_t kind,seq,v0,v1,v2,first_scan,col_peak,col_n,col_result;
    E04Pulse p;
    uint64_t current,product;
    uint16_t pre,post;
    E17Integral iv;
} Log;
static Log logbuf[1024],expected[1024];
static uint32_t logn;

static void wave_add(uint32_t seq,const uint16_t *v){
    assert(logn<1024u);
    logbuf[logn++]=(Log){.kind=1,.seq=seq,.v0=v[0],.v1=v[1],.v2=v[2]};
}
static void pulse_finish(uint32_t boundary){
    assert(pulse_config==1 && pulse_accepted==1);
    assert(logn<1024u);
    logbuf[logn++]=(Log){.kind=2,.p=pulse,.first_scan=pulse_first_scan,.pre=pulse_pre,.post=mirror[(boundary+3u)&(SYNC_MIRROR-1u)][0],.current=work.sum_current,.product=work.sum_raw_product,.iv=iv_pulse,.col_peak=col_peak_blanked,.col_n=col_n_blanked,.col_result=pulse_col_result};
}
''' + body + r'''
static void reference(uint32_t base){
    for(uint32_t i=base;i!=base+SYNC_HALF;++i){
        while(edge_tail!=edge_head){
            EdgeEvent e=edge_queue[edge_tail&(E04_EDGE_CAP-1u)];
            if(e10_after(e.boundary,i))break;
            if(e10_before(e.boundary,i))++work.edge_order_bad;
            if(e.rising){
                if(pulse_active)++work.edge_order_bad;
                pulse_first_scan=e.boundary;
                pulse_pre=mirror[(e.boundary-3u)&(SYNC_MIRROR-1u)][0];
                pulse_config=shadow.pending?0:shadow.configured_id;pulse_accepted=timing.accepted;
                iv_pulse=(E17Integral){0};e17_pulse_epoch=e17_history_epoch;
                pulse=(E04Pulse){.bus_min=4095u};pulse_active=1;col_peak_blanked=col_n_blanked=0;
            }else{
                if(!pulse_active)++work.edge_order_bad;else {pulse_col_result=e.col;if(e.trip_raw!=UINT16_MAX){if(e.trip_raw>col_peak_blanked)col_peak_blanked=e.trip_raw;++col_n_blanked;}e29_observation(&limits,limit_store.settings,e.col);pulse_finish(e.boundary);}
                pulse_active=0;
            }
            ++edge_tail;
        }
        const uint16_t *v=mirror[i&(SYNC_MIRROR-1u)];
        if(pulse_active){
            uint32_t vb=v[0],ic=v[1],vc=v[2];
            if((limit_store.settings.blank_us||limit_store.settings.col_dv)&&i-pulse_first_scan>=(limit_store.settings.blank_us+1u)/2u+2u){
                if(vc>col_peak_blanked)col_peak_blanked=vc;
                ++col_n_blanked;
            }
            if(!(limit_store.settings.blank_us||limit_store.settings.col_dv)||i-pulse_first_scan>=(limit_store.settings.blank_us+1u)/2u+2u){
                if(vc>iv_scale.voltage[1].hi||ic>=4095u)iv_pulse.vce_bad=true;
                else{
                    int32_t ce=(int32_t)e17_voltage(&iv_scale.voltage[1],vc)-(int32_t)((e17_current(&iv_scale,ic)+50u)/100u);
                    if(ce>iv_pulse.vce_peak)iv_pulse.vce_peak=(uint16_t)ce;
                    iv_pulse.vce_seen=true;
                }
            }
            ++iv_pulse.n;
            if(vb>iv_scale.voltage[0].hi||vc>iv_scale.voltage[1].hi||ic>=4095u)++iv_pulse.bad;
            else{
                int32_t p=(int32_t)e17_current(&iv_scale,ic)*((int32_t)e17_voltage(&iv_scale.voltage[0],vb)-e17_voltage(&iv_scale.voltage[1],vc));
                if(p<0)++iv_pulse.neg;
                iv_pulse.sum+=p;
            }
            if(!pulse.n)pulse.bus_first=vb;
            pulse.bus_last=vb;if(vb<pulse.bus_min)pulse.bus_min=vb;
            if(ic>pulse.ipeak)pulse.ipeak=ic;
            if(vc>pulse.col_peak)pulse.col_peak=vc;
            ++pulse.n;work.sum_current+=ic;work.sum_raw_product+=(uint64_t)ic*vc;
        }
        if(wave_step&&i==next_wave){wave_add(i,v);next_wave+=wave_step;}
    }
}
/* Compare exact emitted waveform indices/values, pulse records, ordering
 * and 64-bit sums, including aligned/wrapped halves, edge on a block
 * boundary, full-scale products, and 32-bit queue index rollover. */
static void run(uint32_t step,uint32_t offset,int fast,uint32_t origin){
    replay_origin=origin;replay_offset=offset;off_samples=0;
    edge_head=edge_tail=UINT32_MAX-7u;
    for(unsigned i=0;i<sizeof boundaries/sizeof boundaries[0];++i){
        edge_queue[edge_head&(E04_EDGE_CAP-1u)]=(EdgeEvent){boundaries[i]+offset+origin,(i&1u)==0u,COL_OFF,(i&1u)&&i%3==0?3000u:UINT16_MAX};
        ++edge_head;
    }
    pulse_active=logn=col_peak_blanked=col_n_blanked=pulse_col_result=0;next_wave=origin;wave_step=step;
    energy_window=(E16Window){.start=origin};e17_reset(&rolling,origin,500000u);memset(mirror,0,sizeof mirror);
    memset(&pulse,0,sizeof pulse);memset(&work,0,sizeof work);
    for(uint32_t base=0;base<4096;base+=SYNC_HALF){
        for(uint32_t k=0;k<SYNC_HALF;++k){
            uint32_t i=base+k;
            uint16_t *v=mirror[(i+origin)&(SYNC_MIRROR-1u)];
            v[0]=(uint16_t)((i*97u+offset*31u)&4095u);
            v[1]=(i>=1024u&&i<1536u)?4095u:(uint16_t)((i*263u+offset*7u)&4095u);
            v[2]=(i>=1024u&&i<1536u)?4095u:(uint16_t)((i*73u+offset*23u)&4095u);
        }
        if(fast)work_block(base+origin);else reference(base+origin);
    }
    assert(!pulse_active && edge_head==edge_tail && !work.edge_order_bad);
    if(fast)assert(off_samples>0);
}
int main(void){
    E13Config c={.mask=7};
    assert(e13_add(&c.fit[0],0,0)&&e13_add(&c.fit[0],4000000,800000));
    assert(e13_add(&c.fit[1],0,0)&&e13_add(&c.fit[1],3900000,800000));
    e17_prepare(&iv_scale,&c);
    const uint32_t steps[]={0,25,50,1000,7};
    const uint32_t blanks[]={0,1,20,200};
    for(unsigned b=0;b<4;++b){limit_store.settings.blank_us=blanks[b];
    for(unsigned wrap=0;wrap<2;++wrap){
    uint32_t origin=wrap?UINT32_MAX-2047u:0u;
    for(unsigned s=0;s<sizeof steps/sizeof steps[0];++s){
        for(uint32_t off=0;off<256;off+=7){
            run(steps[s],off,0,origin);
            uint32_t n=logn,nw=next_wave;
            uint64_t c=work.sum_current,p=work.sum_raw_product;
            memcpy(expected,logbuf,n*sizeof(Log));
            run(steps[s],off,1,origin);
            assert(n==logn&&nw==next_wave&&c==work.sum_current&&p==work.sum_raw_product);
            for(uint32_t i=0;i<n;++i){
                const Log *a=&expected[i],*b=&logbuf[i];
                assert(a->kind==b->kind&&a->seq==b->seq&&a->v0==b->v0&&a->v1==b->v1&&a->v2==b->v2);
                assert(a->p.n==b->p.n&&a->p.ipeak==b->p.ipeak&&a->p.bus_first==b->p.bus_first);
                assert(a->p.bus_last==b->p.bus_last&&a->p.bus_min==b->p.bus_min&&a->p.col_peak==b->p.col_peak);
                assert(a->iv.sum==b->iv.sum&&a->iv.n==b->iv.n&&a->iv.bad==b->iv.bad&&a->iv.neg==b->iv.neg);
                assert(a->iv.vce_peak==b->iv.vce_peak&&a->iv.vce_seen==b->iv.vce_seen&&a->iv.vce_bad==b->iv.vce_bad);
                assert(a->col_peak==b->col_peak&&a->col_n==b->col_n&&a->col_result==b->col_result);
                assert(a->current==b->current&&a->product==b->product&&a->first_scan==b->first_scan&&a->pre==b->pre&&a->post==b->post);
            }
        }
    }
    }
    }
    puts("E35 actual work_block replay matches per-scan reference and captures only guarded off scans");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp) / "replay.c"
    exe = Path(tmp) / "replay"
    src.write_text(harness)
    subprocess.run(["gcc", "-Og", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-pedantic", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                    "-I", str(root / "Core/Inc"), str(src), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)


