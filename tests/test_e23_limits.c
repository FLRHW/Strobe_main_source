#include "e23_limits.h"
#include <assert.h>
#include <stdio.h>
#define V(x) ((E23Value){(x),true})
#define NA ((E23Value){0,false})
int main(void){
    E23Config c={.max_energy_mj=1000,.max_power_dw=500,.energy_action=E23_WARN,
        .power_action=E23_DISARM,.measured_source=E23_CAP,.predictive_energy=true,.predictive_power=true};
    assert(e23_config_valid(&c));
    E23State s={0};
    e23_energy(&s,&c,V(1000),V(5000));assert(!s.active&&!s.latched);
    e23_energy(&s,&c,V(1001),V(0));assert(s.active==E23_ENERGY&&s.latched==E23_ENERGY&&!s.disarm);
    e23_ack(&s,E23_ENERGY);assert(s.latched==E23_ENERGY);
    e23_energy(&s,&c,NA,V(0));assert(s.active==E23_ENERGY&&s.unknown==E23_ENERGY);
    e23_ack(&s,255);assert(s.latched==E23_ENERGY);
    e23_power(&s,&c,V(501),V(0));assert(s.disarm==E23_POWER);
    e23_power(&s,&c,NA,V(0));assert(s.disarm==E23_POWER); /* invalid cannot clear trip */
    e23_energy(&s,&c,V(999),NA);assert(!(s.active&E23_ENERGY)&&!(s.unknown&E23_ENERGY));
    e23_ack(&s,255);assert(s.latched==E23_POWER);
    e23_power(&s,&c,V(500),NA);assert(!s.disarm&&!s.active&&s.latched==E23_POWER);
    e23_ack(&s,255);assert(!s.latched);
    c.measured_source=E23_LAMP;
    e23_energy(&s,&c,V(2000),V(0));assert(!s.active);
    c.measured_source=E23_BOTH;
    e23_energy(&s,&c,NA,V(1001));assert(s.active&E23_ENERGY);
    e23_energy(&s,&c,V(0),NA);assert(s.unknown&E23_ENERGY);
    e23_energy(&s,&c,V(0),V(0));assert(!s.active&&!s.unknown);
    c.energy_action=E23_OFF;e23_energy(&s,&c,V(UINT32_MAX),V(UINT32_MAX));assert(!s.active);
    e23_ack(&s,255);assert(!s.latched);
    c.energy_action=E23_DISARM;
    e23_prediction(&s,&c,NA,NA);assert(s.unknown==(E23_PRED_ENERGY|E23_PRED_POWER));
    e23_prediction(&s,&c,V(1001),V(501));assert(s.disarm==(E23_PRED_ENERGY|E23_PRED_POWER));
    e23_prediction(&s,&c,V(0),V(0));assert(!s.disarm&&s.latched==(E23_PRED_ENERGY|E23_PRED_POWER));
    assert(e23_cap_bound(400,6000).value==72000); /* 72 J */
    assert(e23_cap_bound(5,1).value==1); /* conservative rounding */
    assert(e23_cap_bound(60000,10000).value==30000000);
    assert(!e23_cap_bound(0,100).valid&&!e23_cap_bound(60001,100).valid);
    assert(e23_pred_power(V(1000),100).value==10); /* 1 J at 1 Hz => 1 W */
    assert(e23_pred_power(V(72000),500).value==3600);
    assert(e23_pred_power(V(1),5).value==1);
    assert(e23_pred_power(V(1000),29999).valid&&e23_pred_power(V(1000),29999).value==3000);
    assert(!e23_pred_power(V(1000),30000).valid);
    assert(!e23_pred_power(NA,100).valid&&!e23_pred_power(V(1),0).valid);
    c.max_energy_mj=0;assert(!e23_config_valid(&c));
    c.energy_action=E23_OFF;assert(e23_config_valid(&c));
    puts("E23 integer limits, source selection, invalid/latch/ack and prediction arithmetic PASS");
}
