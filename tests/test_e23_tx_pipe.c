#include "e23_tx_pipe.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    E23TxPipe p={0};
    assert(e23_tx_room(&p)&&!e23_tx_start(&p)&&!e23_tx_complete(&p));
    e23_tx_publish(&p);assert(e23_tx_start(&p)&&e23_tx_room(&p));
    e23_tx_publish(&p);assert(!e23_tx_room(&p)&&!e23_tx_start(&p));
    assert(e23_tx_complete(&p)&&e23_tx_start(&p)&&e23_tx_slot(p.tail)==1);
    assert(e23_tx_complete(&p)&&!e23_tx_start(&p)&&e23_tx_room(&p));
    /* Completion during encoding: tail consumes first; unpublished slot
       cannot start until the producer actually publishes it. */
    e23_tx_publish(&p);assert(e23_tx_start(&p));
    uint32_t slot=e23_tx_slot(p.head);
    assert(e23_tx_complete(&p)&&!e23_tx_start(&p));
    assert(slot==e23_tx_slot(p.head));e23_tx_publish(&p);assert(e23_tx_start(&p));
    assert(e23_tx_complete(&p));
    p.head=p.tail=UINT32_MAX;
    e23_tx_publish(&p);assert(e23_tx_start(&p));
    e23_tx_publish(&p);assert(!e23_tx_room(&p));
    assert(e23_tx_complete(&p)&&e23_tx_start(&p));
    assert(e23_tx_complete(&p)&&p.head==p.tail);
    puts("E23 TX two-slot publication, completion/encoding interleave and wrap PASS");
}
