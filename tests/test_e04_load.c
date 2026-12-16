#include "e04_load.h"
#define SW_E04_FAST_CRC 1
#include "strobe_wire.h"
#include <assert.h>
#include <stdio.h>
static uint16_t crc_reference(uint16_t c,uint8_t b){
    c^=(uint16_t)b<<8;
    for(unsigned bit=0;bit<8;++bit)c=(uint16_t)((c&0x8000u)?((uint32_t)c<<1)^0x1021u:(uint32_t)c<<1);
    return c;
}
static void test_crc(void){
    for(uint32_t c=0;c<=UINT16_MAX;++c)
        for(uint32_t b=0;b<=UINT8_MAX;++b)
            assert(sw_crc_fast_step((uint16_t)c,(uint8_t)b)==crc_reference((uint16_t)c,(uint8_t)b));
    assert(sw_crc((const uint8_t *)"123456789",9)==0x29b1u);
}
static void test_span(void){
    uint16_t v[E04_SPAN_MAX][3];
    E04Pulse p={.bus_min=4095u},reference=p;
    uint64_t current=0,product=0,ref_current=0,ref_product=0;
    for(unsigned round=0;round<8;++round){
        for(unsigned i=0;i<E04_SPAN_MAX;++i){
            v[i][0]=(uint16_t)((i*189u+round*37u)&4095u);
            v[i][1]=round==0?4095u:(uint16_t)((i*257u+round*93u)&4095u);
            v[i][2]=round==0?4095u:(uint16_t)((i*73u+round*137u)&4095u);
        }
        unsigned at=0;
        while(at<E04_SPAN_MAX){
            unsigned n=round==0?E04_SPAN_MAX:1u+((at*31u+round*7u)%79u);
            if(n>E04_SPAN_MAX-at)n=E04_SPAN_MAX-at;
            e04_accum_span(&p,&v[at],n,&current,&product);
            for(unsigned k=at;k<at+n;++k){
                uint32_t vb=v[k][0],ic=v[k][1],vc=v[k][2];
                if(!reference.n)reference.bus_first=vb;
                reference.bus_last=vb;
                if(vb<reference.bus_min)reference.bus_min=vb;
                if(ic>reference.ipeak)reference.ipeak=ic;
                if(vc>reference.col_peak)reference.col_peak=vc;
                ++reference.n;
                ref_current+=ic;ref_product+=(uint64_t)ic*vc;
            }
            assert(p.n==reference.n&&p.bus_first==reference.bus_first&&p.bus_last==reference.bus_last);
            assert(p.bus_min==reference.bus_min&&p.ipeak==reference.ipeak&&p.col_peak==reference.col_peak);
            assert(current==ref_current&&product==ref_product);
            at+=n;
        }
    }
    e04_accum_span(&p,v,0,&current,&product);
    assert(p.n==reference.n&&current==ref_current&&product==ref_product);
}
int main(void){
    test_crc();test_span();
    assert(e04_edge_boundary(100,1)==101);
    assert(e04_edge_boundary(105,0)==103); /* two interior scans */
    assert(e04_wave_step(0)==0 && e04_wave_step(500)==1000);
    assert(e04_wave_step(10000)==50 && e04_wave_step(20000)==25);
    assert(e04_queue_used(3u,UINT32_MAX-2u)==6);
    assert(E04_WAVE_SAMPLES*6u+8u<=110u);
    assert(E04_PULSE_RECORDS*16u+8u<=110u);
    puts("E04B queue/decimation, exhaustive CRC and span arithmetic PASS");
}
