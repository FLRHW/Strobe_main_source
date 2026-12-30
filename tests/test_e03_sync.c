#include "e03_sync.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    SyncPlan p;
    assert(sync_plan(20000,10,&p)&&p.high==442u&&p.width==1772u&&p.period==850008u);
    assert(sync_plan(5,800000,&p)&&p.period==3400000008u);
    assert(!sync_plan(30000,10,&p)&&!sync_plan(20000,2501,&p));
    assert(sync_plan(20000,2475,&p));
    assert(sync_plan(29999,1650,&p)&&!sync_plan(29999,1651,&p));
    assert(sync_extend(65500u,4)==65540u);
    assert(sync_extend(131072u,256)==131328u);
    assert(sync_dma_lag(1,1536)==1);
    assert(sync_dma_lag(1,1533)==0);
    assert(sync_dma_lag(512,0)==0);
    assert(sync_dma_lag(513,1535)==1);
    assert(sync_dma_lag(0,1533)==511);
    assert(sync_phase_clear(15,50,80));
    assert(!sync_phase_clear(290,5,20));
    assert(!sync_phase_clear(1,30,60));
    assert(!sync_phase_clear(200,325,326));
    puts("E03 trigger alignment arithmetic PASS");
}
