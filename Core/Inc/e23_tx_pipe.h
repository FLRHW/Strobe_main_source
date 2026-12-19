#ifndef E23_TX_PIPE_H
#define E23_TX_PIPE_H
#include <stdint.h>
#include <stdbool.h>
/* Two slots: producer prepares unpublished head in foreground; DMA IRQ
 * consumes published tail. Publish/start must be serialized with the IRQ.
 * Unsigned subtraction is intentional across counter wrap. */
typedef struct {volatile uint32_t head,tail,busy;} E23TxPipe;
static inline bool e23_tx_room(const E23TxPipe *p){return p->head-p->tail<2u;}
static inline uint32_t e23_tx_slot(uint32_t count){return count&1u;}
static inline void e23_tx_publish(E23TxPipe *p){++p->head;}
static inline bool e23_tx_start(E23TxPipe *p){
    if(p->busy||p->head==p->tail)return false;
    p->busy=1;return true;
}
static inline bool e23_tx_complete(E23TxPipe *p){
    if(!p->busy)return false;
    ++p->tail;p->busy=0;return true;
}
#endif
