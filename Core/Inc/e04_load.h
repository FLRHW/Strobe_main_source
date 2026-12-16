#ifndef E04_LOAD_H
#define E04_LOAD_H
#include <stdint.h>
#define E04_QCAP 8u
#define E04_EDGE_CAP 16u
#define E04_WAVE_SAMPLES 16u
#define E04_PULSE_RECORDS 6u
#define E04_FRAME_BYTES 126u
/* Retain only scans safely interior to the GPIO-command bracket, including
 * an extra trigger guard when TIM4 count is near a rollover. */
static inline uint32_t e04_edge_boundary(uint32_t trigger_count,uint32_t rising)
{
    return rising?trigger_count+1u:trigger_count-2u;
}
static inline uint32_t e04_wave_step(uint32_t hz)
{
    return hz?500000u/hz:0u;
}
static inline uint32_t e04_queue_used(uint32_t head,uint32_t tail){return head-tail;}
/* Each span is within one complete, aligned 256-scan half. Even a
 * full-scale 12-bit product sum fits in uint32_t for that span. */
#define E04_SPAN_MAX 256u
_Static_assert((uint64_t)E04_SPAN_MAX*4095u*4095u<=UINT32_MAX,"span accumulator");
typedef struct {uint32_t n,ipeak,bus_first,bus_last,bus_min,col_peak;} E04Pulse;
static inline __attribute__((always_inline)) void e04_accum_span(E04Pulse *p,uint16_t (*v)[3],uint32_t n,
                                  uint64_t *current,uint64_t *product)
{
    if(!n)return;
    if(!p->n)p->bus_first=v[0][0];
    uint32_t imin=p->bus_min,ipk=p->ipeak,cpk=p->col_peak;
    uint32_t s=0,sp=0;
    p->bus_last=v[n-1u][0];
    for(uint32_t k=0;k<n;++k){
        uint32_t vb=v[k][0],ic=v[k][1],vc=v[k][2];
        if(vb<imin)imin=vb;
        if(ic>ipk)ipk=ic;
        if(vc>cpk)cpk=vc;
        s+=ic;sp+=ic*vc;
    }
    p->bus_min=imin;p->ipeak=ipk;p->col_peak=cpk;p->n+=n;
    *current+=s;*product+=sp;
}
#endif
