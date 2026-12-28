#include <assert.h>
#include <stdio.h>
#include "e25_limits.h"

int main(void){
    E25Settings x={20000,500,3,0,0};E25Runtime r={0};
    E23Value cap={10000,true},lamp={21000,true},missing={0};
    assert(e25_settings_valid(x)&&e25_equal(x,e25_unpack(x.energy_mj,e25_pack(x))));
    assert(!e25_settings_valid((E25Settings){9999100,0,0,0,0}));
    assert(!e25_settings_valid((E25Settings){123,0,0,0,0}));
    assert(!e25_settings_valid((E25Settings){100,100000,0,0,0}));
    assert(!e25_settings_valid((E25Settings){100,0,16,0,0}));
    assert(e25_can_arm(x,true,true)&&!e25_can_arm(x,false,true)&&!e25_can_arm(x,true,false));
    e25_epoch(&r,x);
    e25_prediction(&r,x,missing);assert(!e25_trip(&r,x));
    e25_power(&r,x,true,missing,missing);assert(!e25_trip(&r,x)); /* no completed pulse */
    e25_pulse(&r,x,cap,lamp);assert(e25_trip(&r,x)==E23_ENERGY);
    e25_ack(&r,E25_ALL);assert(r.limit.latched==E23_ENERGY);
    e25_epoch(&r,x);assert(!e25_trip(&r,x)&&r.limit.latched==E23_ENERGY);
    e25_pulse(&r,x,cap,cap);assert(!e25_trip(&r,x));
    e25_ack(&r,E25_ALL);assert(!r.limit.latched);
    e25_pulse(&r,x,missing,cap);assert(e25_trip(&r,x)==E23_ENERGY&&r.invalid_active==E23_ENERGY);
    e25_ack(&r,E25_ALL);assert(r.invalid_latched==E23_ENERGY);
    e25_epoch(&r,x);assert(!e25_trip(&r,x)&&r.invalid_latched==E23_ENERGY);
    e25_pulse(&r,x,cap,cap);e25_ack(&r,E25_ALL);assert(!r.invalid_latched);
    e25_power(&r,x,false,missing,missing);assert(!e25_trip(&r,x));
    e25_power(&r,x,true,(E23Value){501,true},(E23Value){500,true});assert(e25_trip(&r,x)==E23_POWER);
    e25_power(&r,x,true,(E23Value){500,true},(E23Value){500,true});assert(!e25_trip(&r,x));
    e25_ack(&r,E25_ALL);assert(!r.limit.latched);
    e25_power(&r,x,true,missing,(E23Value){0,true});assert(e25_trip(&r,x)==E23_POWER);
    e25_epoch(&r,x);e25_prediction(&r,x,(E23Value){20001,true});assert(e25_trip(&r,x)==E23_PRED_ENERGY);
    assert(!(r.limit.active&E23_PRED_POWER));
    E25Settings warn=x;warn.policy=0;e25_epoch(&r,warn);
    e25_pulse(&r,warn,cap,lamp);assert(r.limit.active&E23_ENERGY);assert(!e25_trip(&r,warn));
    e25_pulse(&r,warn,cap,missing);assert(!e25_trip(&r,warn)&&r.invalid_active&E23_ENERGY);
    E25Settings off={0};e25_epoch(&r,off);assert(!e25_trip(&r,off)&&!r.limit.unknown);
    e25_ack(&r,E25_ALL);assert(!r.limit.latched&&!r.invalid_latched);

    E25Record a,b,blank;
    for(unsigned i=0;i<E25_NV_WORDS;++i)blank.w[i]=UINT32_MAX;
    assert(e25_record_encode(&a,x)&&e25_record_decode(&a,&off)&&e25_equal(x,off));
    b=a;b.w[3]=1;assert(!e25_record_decode(&b,&off));
    for(unsigned i=0;i<E25_NV_WORDS;++i){b=a;b.w[i]^=1;assert(!e25_record_decode(&b,&off));}
    E25Journal j={.valid=true};
    e25_scan(&j,0,true,&blank);assert(j.valid&&j.next==0);
    e25_scan(&j,1,true,&a);assert(j.valid&&j.next==2&&e25_equal(j.settings,x));
    /* Every torn programming boundary rejects nonblank last record. */
    for(unsigned n=2;n<E25_NV_WORDS;n+=2){
        b=blank;for(unsigned i=0;i<n;++i)b.w[i]=a.w[i];
        E25Journal torn=j;e25_scan(&torn,2,true,&b);
        assert(!torn.valid&&torn.next==3&&e25_equal(torn.settings,x));
    }
    e25_scan(&j,2,false,&blank);assert(!j.valid&&j.next==3&&e25_equal(j.settings,x));
    e25_scan(&j,3,true,&blank);assert(!j.valid);
    assert(e25_record_encode(&b,(E25Settings){100,10,0,0,0}));
    e25_scan(&j,4,true,&b);assert(j.valid&&j.next==5&&j.settings.energy_mj==100);
    puts("E25 runtime policy, rearm/ack, invalid measurement, journal/torn record PASS");
}
