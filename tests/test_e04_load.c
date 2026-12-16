#include "e04_load.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    assert(e04_edge_boundary(100,1)==101);
    assert(e04_edge_boundary(105,0)==103); /* two interior scans */
    assert(e04_wave_step(0)==0 && e04_wave_step(500)==1000);
    assert(e04_wave_step(10000)==50 && e04_wave_step(20000)==25);
    assert(e04_queue_used(3u,UINT32_MAX-2u)==6);
    assert(E04_WAVE_SAMPLES*6u+8u<=110u);
    assert(E04_PULSE_RECORDS*16u+8u<=110u);
    puts("E04 queue/decimation arithmetic PASS");
}
