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
    assert(e29_raw_upper(NULL,volt,100,200,&upper)&&upper==100u);
    assert(!e29_raw_upper(NULL,volt,4094,201,&upper));
    assert(!e29_raw_upper(NULL,bad,4094,30,&upper));
    assert(!e29_raw_upper(NULL,volt,4095,30,&upper));
    E26Snapshot x={.seq=1,.config={.cap=5},.limits={10000,1000,7,200,20},.valid=true},out;
    E25Runtime rt={0};
    E25Settings lim=x.limits;
    e25_epoch(&rt,lim);assert(rt.limit.unknown&E29_COL);
    e29_observation(&rt,lim,COL_TRIP);assert(e25_trip(&rt,lim)&E29_COL);
    e29_observation(&rt,lim,COL_NO_WINDOW);assert(!(e25_trip(&rt,lim)&E29_COL)&&(rt.limit.unknown&E29_COL)&&(rt.limit.latched&E29_COL));
    e29_observation(&rt,lim,COL_INVALID);assert(e25_trip(&rt,lim)&E29_COL);
    e29_observation(&rt,lim,COL_CLEAR);assert(!(e25_trip(&rt,lim)&E29_COL)&&!(rt.limit.unknown&E29_COL));
    lim.policy=0;e29_observation(&rt,lim,COL_TRIP);assert(!(e25_trip(&rt,lim)&E29_COL)&&(rt.limit.active&E29_COL));
    lim.policy=E30_COL_WARN;e29_observation(&rt,lim,COL_TRIP);
    assert(!(e25_trip(&rt,lim)&E29_COL)&&(rt.limit.active&E29_COL));
    assert(e30_col_next(7)==11&&e30_col_next(11)==3&&e30_col_next(3)==7);
    assert(!e25_settings_valid((E25Settings){0,0,12,0,0}));
    assert(!e25_settings_valid((E25Settings){0,0,0,201,0}));
    assert(!e25_settings_valid((E25Settings){0,0,0,0,201}));
    E26Record rec;
    assert(e26_encode(&rec,&x)&&e26_decode(&rec,&out)&&e25_equal(x.limits,out.limits));
    /* Same legacy encoding: 0 -> LIMIT, 4 -> DISARM. Advisory WARN
       uses a formerly unused high bit, including status and journal. */
    x.limits.policy=3;
    assert(e26_encode(&rec,&x)&&e26_decode(&rec,&out)&&out.limits.policy==3);
    x.limits.policy=11;
    assert(e26_encode(&rec,&x)&&e26_decode(&rec,&out)&&e25_equal(x.limits,out.limits));
    assert(e30_col_pack(x.limits)&0x80000000u);
    assert(e25_equal(x.limits,e30_col_unpack(x.limits.energy_mj,x.limits.power_dw,e30_col_pack(x.limits),x.limits.blank_us)));
    /* Legacy out-of-range record: retain calibration/cap/sequence, mark
       invalid and propose tighter limits rather than falling back. */
    rec.w[36]=3|(10000u<<3);rec.w[37]=1|(999999u<<2);
    rec.w[38]=e11_crc(rec.w,38);
    assert(e26_decode(&rec,&out)&&!out.valid&&out.config.cap==5&&out.seq==1);
    assert(out.limits.col_dv==200&&out.limits.blank_us==200&&!e25_can_arm(out.limits,out.valid,true));
    /* DMA candidate is only eligible if a complete post-gate scan exists. */
    assert(e30_trip_sample(100,101,0)&&!e30_trip_sample(100,101,1));
    assert(e30_trip_sample(65535,0,0)&&!e30_trip_sample(100,100,0));
    assert(!e30_trip_sample(100,104,2));
    uint16_t a[64][3]={{0}};
    a[63][2]=123;a[0][2]=432;a[1][2]=4095;
    assert(e30_off_peak((const uint16_t (*)[3])a,63,63,2)==432);
    assert(e30_off_peak((const uint16_t (*)[3])a,63,UINT32_MAX,3)==4095);
    x.limits=(E25Settings){10000,1000,3,0,0};
    assert(e26_encode(&rec,&x)&&rec.w[36]==3&&rec.w[37]==1);
    assert(e26_decode(&rec,&out)&&e25_equal(x.limits,out.limits));
    x.limits.blank_us=1000000;
    assert(!e26_encode(&rec,&x));
    x.limits.blank_us=0;x.limits.col_dv=10001;
    assert(!e26_encode(&rec,&x));
    puts("E30 collector policy, sample bounds and journal migration PASS");
}
