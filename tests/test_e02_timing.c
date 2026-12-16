#include "e02_timing.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    E02Plan p;
    assert(e02_plan(5,999999,&p) && p.period==3000000000u);
    assert(e02_plan(29999,10,&p) && p.width_cycles==1500u);
    assert(e02_plan(29999,1650,&p) && p.width_cycles==247500u);
    assert(!e02_plan(29999,1667,&p));
    assert(!e02_plan(4,100,&p) && !e02_plan(30000,100,&p));
    assert(!e02_plan(100,9,&p) && !e02_plan(100,1000000,&p));
    for (uint32_t us=10;us<=999999;us+=17) {
        assert(e02_plan(5,us,&p));
        assert(p.div>=1 && p.width_ticks>=1 && p.width_ticks<=65535);
        assert(p.width_cycles==p.div*p.width_ticks);
        assert(p.width_cycles<=us*150u && us*150u-p.width_cycles<p.div);
        assert(p.width_cycles+p.div<p.period);
    }
    const uint32_t v[]={1500,65535,65536,65537,150000000,3000000000u};
    for (unsigned i=0;i<sizeof v/sizeof *v;i++) {
        assert(e02_unwrap((uint16_t)v[i],v[i]+500u)==v[i]);
        assert(e02_unwrap((uint16_t)v[i],v[i]-500u)==v[i]);
    }
    assert(e02_poll_bound(22u,45u)==53u);
    assert(e02_poll_bound(45u,22u)==53u);
    assert(e02_within(1450,1500,53) && e02_within(1553,1500,53));
    assert(!e02_within(1446,1500,53) && !e02_within(1554,1500,53));
    assert(e02_within(3000000020u,3000000000u,53));
    assert(!e02_within(UINT32_MAX,1500u,53));
    puts("E02 timing arithmetic PASS");
}
