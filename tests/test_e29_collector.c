#include <assert.h>
#include <stdio.h>
#include "e29_collector.h"
#include "e26_journal.h"
static uint16_t volt(const void *ctx,uint32_t code){(void)ctx;return (uint16_t)(code*2u);}
static uint16_t bad(const void *ctx,uint32_t code){(void)ctx;return code==10?0:volt(ctx,code);}
int main(void){
    uint16_t upper=0;
    assert(e29_gate_tick(0)==75u);
    assert(e29_gate_tick(1)==113u);
    assert(e29_window(375,0));
    assert(!e29_window(375,10));
    assert(!e29_window(0,0));
    assert(e29_warn_arr(100,200)==301u);
    assert(e29_raw_upper(NULL,volt,4094,30,&upper)&&upper==15u);
    assert(e29_raw_upper(NULL,volt,4094,31,&upper)&&upper==15u);
    assert(e29_raw_upper(NULL,volt,4094,8188,&upper)&&upper==4094u);
    assert(!e29_raw_upper(NULL,volt,4094,8189,&upper));
    assert(!e29_raw_upper(NULL,bad,4094,30,&upper));
    assert(!e29_raw_upper(NULL,volt,4095,30,&upper));
    E26Snapshot x={.seq=1,.config={.cap=5},.limits={10000,1000,7,300,20},.valid=true},out;
    E25Runtime rt={0};
    E25Settings lim=x.limits;
    e25_epoch(&rt,lim);assert(rt.limit.unknown&E29_COL);
    e29_observation(&rt,lim,COL_TRIP);assert(e25_trip(&rt,lim)&E29_COL);
    e29_observation(&rt,lim,COL_NO_WINDOW);assert(!(e25_trip(&rt,lim)&E29_COL)&&(rt.limit.unknown&E29_COL)&&(rt.limit.latched&E29_COL));
    e29_observation(&rt,lim,COL_INVALID);assert(e25_trip(&rt,lim)&E29_COL);
    e29_observation(&rt,lim,COL_CLEAR);assert(!(e25_trip(&rt,lim)&E29_COL)&&!(rt.limit.unknown&E29_COL));
    lim.policy=0;e29_observation(&rt,lim,COL_TRIP);assert(!(e25_trip(&rt,lim)&E29_COL)&&(rt.limit.active&E29_COL));
    E26Record rec;
    assert(e26_encode(&rec,&x)&&e26_decode(&rec,&out)&&e25_equal(x.limits,out.limits));
    x.limits=(E25Settings){10000,1000,3,0,0};
    assert(e26_encode(&rec,&x)&&rec.w[36]==3&&rec.w[37]==1);
    assert(e26_decode(&rec,&out)&&e25_equal(x.limits,out.limits));
    x.limits.blank_us=1000000;
    assert(!e26_encode(&rec,&x));
    x.limits.blank_us=0;x.limits.col_dv=10001;
    assert(!e26_encode(&rec,&x));
    puts("E29 collector arithmetic and journal round-trip PASS");
}
