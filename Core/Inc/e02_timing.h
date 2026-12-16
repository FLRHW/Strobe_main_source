/* E02 experiment-only timing arithmetic. No operational limits implied. */
#ifndef E02_TIMING_H
#define E02_TIMING_H
#include <stdint.h>
#define E02_CLOCK 150000000u
typedef struct { uint32_t period, div, width_ticks, width_cycles; } E02Plan;
static inline int e02_plan(uint32_t centihz, uint32_t us, E02Plan *p)
{
    if (centihz < 5u || centihz > 29999u || us < 10u || us > 999999u ||
        (uint64_t)centihz * us > 50000000ull) return 0;
    uint32_t period = (uint32_t)((15000000000ull + centihz/2u)/centihz);
    uint32_t target = us * 150u;
    uint32_t first = (target + 65534u)/65535u;
    uint32_t best = 0, div = first, ticks = 0;
    /* Minimise downward quantisation; bound search and tick latency. */
    for (uint32_t d=first; d<=first+150u; ++d) {
        uint32_t t=target/d;
        if (t==0u || t>65535u) continue;
        if (t*d>best) { best=t*d; div=d; ticks=t; }
        if (best==target) break;
    }
    if (!ticks || (uint64_t)best+div>=period) return 0;
    *p=(E02Plan){period,div,ticks,best};
    return 1;
}
/* Resolve a 16-bit capture interval using a nearby 32-bit DWT elapsed
 * interval. Caller bounds polling gap to < half a capture wrap. */
static inline uint32_t e02_unwrap(uint16_t cap, uint32_t coarse)
{
    uint32_t residue=(uint16_t)(cap-(uint16_t)coarse);
    return residue<32768u ? coarse+residue : coarse-(65536u-residue);
}
/* Difference between two upper-bracket GPIO observation timestamps may
 * differ from the physical interval by at most the larger sampling gap.
 * Eight extra ticks account for pad/input read synchronisation margin. */
static inline uint32_t e02_poll_bound(uint32_t gap_a, uint32_t gap_b)
{
    return (gap_a>gap_b ? gap_a : gap_b)+8u;
}
static inline int e02_within(uint32_t measured, uint32_t predicted, uint32_t bound)
{
    return measured>=predicted ? measured-predicted<=bound : predicted-measured<=bound;
}
#endif
