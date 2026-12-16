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
#endif
