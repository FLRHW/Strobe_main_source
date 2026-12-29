#ifndef E36_WATCHDOG_H
#define E36_WATCHDOG_H
#include <stdint.h>
#include <stdbool.h>

/* IWDG independent LSI: /8, 1000 counts, nominal 250 ms.
 * DS12589 LSI 29.5..34 kHz -> 235..271 ms, not a pulse-width limiter.
 * Refresh only from completed foreground work; never from an ISR. */
#define E36_IWDG_PRESCALER 1u
#define E36_IWDG_RELOAD 999u
#define E36_WDG_REFRESH_MS 10u
typedef struct { uint32_t stamp, scan; } E36Watchdog;
static inline bool e36_watchdog_due(E36Watchdog *w,uint32_t now,uint32_t scan,
                                    bool acquiring,bool inhibited_safe){
    if((uint32_t)(now-w->stamp)<E36_WDG_REFRESH_MS)return false;
    if(!(inhibited_safe||(acquiring&&scan!=w->scan)))return false;
    w->stamp=now;w->scan=scan;return true;
}
#endif
