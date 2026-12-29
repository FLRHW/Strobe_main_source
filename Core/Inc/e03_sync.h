/* E03 experiment arithmetic, not independent lamp protection. */
#ifndef E03_SYNC_H
#define E03_SYNC_H
#include <stdint.h>
#define SYNC_CLOCK 170000000u
#define SYNC_CYCLES_US (SYNC_CLOCK/1000000u)
#define SYNC_CYCLES_MS (SYNC_CLOCK/1000u)
#define SYNC_TIMER_DIV 4u
#define SYNC_TIMER_HZ (SYNC_CLOCK/SYNC_TIMER_DIV)
#define SYNC_TIMER_4US (4u*SYNC_TIMER_HZ/1000000u)
#define SYNC_RATE 500000u
#define SYNC_PERIOD (SYNC_CLOCK/SYNC_RATE)
#define SYNC_HALF 256u
#define SYNC_BLOCK_CYCLES (SYNC_PERIOD*SYNC_HALF)
_Static_assert(SYNC_CLOCK%SYNC_RATE==0u && SYNC_TIMER_HZ<=UINT32_MAX/100u,"clock arithmetic");
_Static_assert(SYNC_BLOCK_CYCLES==87040u,"512 us acquisition deadline");
#define SYNC_RING 512u
#define SYNC_WORDS (SYNC_RING*3u)
#define SYNC_MIRROR 1024u
#define SYNC_WINDOW 5u
typedef struct {uint32_t high,low,period,width;} SyncPlan;
static inline int sync_plan(uint32_t chz,uint32_t us,SyncPlan *p)
{
    /* Existing dev2 static limits and integer cap, including the 400 ns timer compensation (17 ticks).
       Reject rather than change the supplied experiment profile. */
    if(chz<5u || chz>20000u || us<10u || us>800000u ||
       us>50u*(1000000u/chz)) return 0;
    uint32_t h=(SYNC_TIMER_HZ/500000u)*us/2u+SYNC_TIMER_HZ/2500000u;
    uint32_t l=(SYNC_TIMER_HZ*100u)/chz-h;
    *p=(SyncPlan){h,l,(h+l+2u)*SYNC_TIMER_DIV,(h+1u)*SYNC_TIMER_DIV};
    return 1;
}
/* Extend timer-trigger count around a published completed scan frontier.
   Caller must independently bound trigger lead; a stale count fails. */
static inline uint32_t sync_extend(uint32_t frontier,uint16_t count)
{
    return frontier+(uint16_t)(count-(uint16_t)frontier);
}
/* Complete three-rank scans modulo the 512-scan DMA ring. */
static inline uint32_t sync_dma_lag(uint16_t count,uint32_t remaining)
{
    uint32_t completed=((SYNC_WORDS-remaining)%SYNC_WORDS)/3u;
    return ((uint32_t)count-completed)&(SYNC_RING-1u);
}
static inline int sync_phase_clear(uint32_t lo,uint32_t hi,uint32_t confirm)
{
    return lo>=(12u*SYNC_PERIOD+299u)/300u && lo<=hi && hi<=confirm && confirm<=287u*SYNC_PERIOD/300u;
}
#endif
