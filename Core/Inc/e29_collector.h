#ifndef E29_COLLECTOR_H
#define E29_COLLECTOR_H
#include <stdint.h>
#include <stdbool.h>
#include "e25_limits.h"
#include "e03_sync.h"
enum {COL_OFF,COL_CLEAR,COL_TRIP,COL_NO_WINDOW,COL_INVALID};
static inline void e29_observation(E25Runtime *r,E25Settings x,uint32_t result){
    if(result==COL_OFF)return;
    uint8_t action=x.policy&4u?E23_DISARM:E23_WARN;
    if(result==COL_NO_WINDOW){
        /* Explicit user-selected bypass for a configured short window.
           Historical latches remain visible; no current decision exists. */
        r->limit.active&=(uint8_t)~E29_COL;r->limit.disarm&=(uint8_t)~E29_COL;
    }
    e23_update(&r->limit,E29_COL,action,result==COL_TRIP?E23_EXCEEDED:result==COL_CLEAR?E23_CLEAR:E23_UNKNOWN);
    if(result==COL_INVALID){r->invalid_active|=E29_COL;r->invalid_latched|=E29_COL;}
    else r->invalid_active&=(uint8_t)~E29_COL;
}
/* Pure timing/threshold functions. TIM2 ticks at 42.5 MHz, ADC scans every
 * 2 us. Guard after the requested blanking excludes a conversion begun
 * before the gate. Four further us minimum for a complete observation.
 * This margin is provisional until measured on the target. */
static inline uint32_t e29_gate_tick(uint32_t blank_us){
    return ((blank_us+2u)*(SYNC_TIMER_HZ/500000u)+1u)/2u;
}
static inline bool e29_window(uint32_t high_arr,uint32_t blank_us){
    return blank_us<=E30_BLANK_MAX_US&&high_arr>=e29_gate_tick(blank_us)+SYNC_TIMER_4US;
}
/* Conservative upper raw threshold, valid only on a monotonic calibrated
 * mapping covering the requested limit. ADC saturation is above threshold. */
typedef uint16_t (*E29Voltage)(const void *,uint32_t);
static inline bool e29_raw_upper(const void *ctx,E29Voltage convert,uint32_t hi,
                                 uint32_t dv,uint16_t *upper){
    if(!dv||dv>E30_COL_MAX_DV||!hi||hi>4094u)return false;
    uint16_t previous=convert(ctx,0);
    if(previous==65535u||previous>dv)return false;
    uint32_t first=0;
    for(uint32_t i=1;i<=hi;++i){
        uint16_t v=convert(ctx,i);
        if(v==65535u||v<previous)return false;
        if(!first&&v>dv)first=i;
        previous=v;
    }
    if(!first){
        if(previous!=dv)return false;
        first=hi+1u;
    }
    *upper=(uint16_t)(first-1u);
    return true;
}
/* Early WARN fall preserves original rising-to-rising period. A pending
 * update wins over rewriting ARR, so no already-expired interval is lost. */
static inline uint32_t e29_warn_arr(uint32_t high,uint32_t low){return high+low+1u;}
/* Last completed scan at a stable pre-fall trigger count. Never read DR.
 * Gate count denotes first scan that can start after gate opens. */
static inline bool e30_trip_sample(uint16_t gate,uint16_t count,uint32_t lag){
    return lag<=1u&&(uint16_t)(count-gate)>lag&&(uint16_t)(count-gate)<32768u;
}
#define E30_OFF_SCANS 50u
static inline uint16_t e30_off_peak(const uint16_t (*rows)[3],uint32_t mask,uint32_t start,uint32_t n){
    uint16_t peak=0;
    for(uint32_t k=0;k<n;++k){uint16_t v=rows[(start+k)&mask][2];if(v>peak)peak=v;}
    return peak;
}
#endif
