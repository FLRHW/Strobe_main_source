#ifndef E43_RETIME_H
#define E43_RETIME_H
#include <stdint.h>
/* ARR stores ticks minus one. Called only during a natural low interval,
 * with TIM2 stopped briefly, no pending update, and output inhibited at pin.
 * Existing pulse width remains immutable. Preserve >= 50% OFF time for
 * the previous actual plan and a guard before the next hardware update.
 * No forced update or software-generated edge. */
static inline uint32_t e43_low_arr(uint32_t previous_high, uint32_t next_high,
                                  uint32_t next_low, uint32_t elapsed)
{
    uint32_t period=next_high+next_low+2u;
    uint32_t previous=previous_high+1u;
    uint32_t low=period>previous?period-previous:0u;
    if(low<previous)low=previous;
    uint32_t arr=low-1u;
    if(arr<elapsed+128u)arr=elapsed+128u;
    return arr;
}
#endif
