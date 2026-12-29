#ifndef E19_DIAG_H
#define E19_DIAG_H
#include <stdbool.h>
#include <stdint.h>
#define E19_DIAG 29u
#define E21_TIMING 30u
#define E23_TRANSPORT 31u
/* counters: valid, CRC, framing, type/length, loss, missing sequence,
 * duplicate/backward, heartbeat timeout. Reasons are first stop triggers. */
enum {D_RX,D_CRC,D_FRAME,D_TYPE,D_LOSS,D_GAP,D_DUP,D_TIMEOUT};
enum {D_NONE,D_HELLO,D_WIRE,D_SEQUENCE,D_UART,D_HEARTBEAT,D_COMMAND,D_CAL,D_FAULT,D_LIMIT};
#define E19_MAIN_VERSION 0x020014u
#define E19_MAIN_CAPS 255u /* diagnostics, bounded recovery, timing detail, TX pipeline, edge fault detail */
/* Width remains the last completed edge-to-edge observation while
 * inhibited. Frequency remains an active-output measurement. */
static inline uint16_t e32_timing_valid(bool fault,bool running,uint32_t width,uint32_t period){
    if(fault||!width)return 0u;
    return (1u<<11)|(running&&period?(1u<<12):0u);
}
#endif

