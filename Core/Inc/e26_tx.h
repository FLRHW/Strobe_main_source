#ifndef E26_TX_H
#define E26_TX_H
#include <stdbool.h>
#include <stdint.h>
/* Control and pulse FIFO capacity is independent. Two control slots are
 * reserved for the atomic periodic status/telemetry pair. */
#define E26_PULSE_CAP 8u
#define E26_CONTROL_RESERVE 2u
enum {E26_CONTROL=0,E26_PULSE=1,E26_WAVE=2,E26_CAPTURE=3,E26_EMPTY=4};
typedef struct {uint8_t last_high,high_run;} E26Arbiter;
static inline bool e26_room(uint32_t head,uint32_t tail,uint32_t cap,uint32_t n){
    return n<=cap && head-tail<=cap-n;
}
/* Alternate control and pulse when both pending; after at most four high
 * frames give eligible capture/wave a turn. Capture pacing remains external. */
static inline unsigned e26_pick(E26Arbiter *s,bool control,bool pulse,bool wave,bool capture){
    if((control||pulse)&&(!(wave||capture)||s->high_run<4u)){
        unsigned k=control&&pulse?(s->last_high==E26_CONTROL?E26_PULSE:E26_CONTROL):control?E26_CONTROL:E26_PULSE;
        s->last_high=(uint8_t)k;
        if(s->high_run<4u)++s->high_run;
        return k;
    }
    if(capture||wave){s->high_run=0;return capture?E26_CAPTURE:E26_WAVE;}
    return E26_EMPTY;
}
#endif
