#include "e13_cal.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    E13Fit f={0};uint32_t mv;
    assert(!e13_add(&f,1000000,400000));
    assert(e13_add(&f,20,0));
    assert(!e13_add(&f,21,400000));
    assert(e13_add(&f,2000020,600000));
    assert(e13_scale(&f,1000020,&mv)&&mv==300000);
    assert(e13_add(&f,1333353,400000)); /* insertion out of reference order */
    assert(e13_add(&f,2666687,800000));
    assert(f.n==4&&f.p[1].mv==400000&&f.p[3].mv==800000&&f.maxerr<=2);
    assert(e13_scale(&f,2000020,&mv)&&mv>=599998&&mv<=600002);
    assert(!e13_scale(&f,4095000,&mv));
    E13Fit before=f;
    assert(!e13_add(&f,1666687,500000)&&!memcmp(&f,&before,sizeof f));
    assert(!e13_add(&f,1000000,600000)&&!memcmp(&f,&before,sizeof f));
    assert(e13_add(&f,1990020,600000)&&f.n==4&&f.maxerr>1000);
    assert(e13_add(&f,23,0)&&f.n==1&&!f.gain&&!f.p[1].raw);
    E11Config old={.cap=5,.mask=5,.generation=3,.fit={{7,218412,60500},{4,237061,60500}}};
    E11Record legacy;E13Config c,decoded;
    assert(e11_encode(&legacy,&old)&&e13_import(&legacy,&c));
    assert(c.generation==3&&c.cap==5&&c.fit[1].p[1].raw==237061);
    for(unsigned j=0;j<4095;++j){
        uint32_t a=0,b=0;bool x=e11_scale(old.fit[0],1000*j,&a),y=e13_scale(&c.fit[0],1000*j,&b);
        assert(x==y&&(!x||a==b));
    }
    c.fit[0]=before;c.generation=4;
    E13Record r,bad;
    assert(e13_encode(&r,&c)&&e13_decode(&r,&decoded)&&!memcmp(&c,&decoded,sizeof c));
    for(unsigned i=0;i<E13_NV_WORDS;++i){
        bad=r;bad.word[i]^=1;assert(!e13_decode(&bad,&decoded));
    }
    bad=r;bad.word[31]=UINT32_MAX;assert(!e13_decode(&bad,&decoded));
    assert(!e13_import((const E11Record *)&r,&decoded));
    E13Fit max={0};
    assert(e13_add(&max,0,0)&&e13_add(&max,4000000,980000)&&e13_add(&max,4050000,990000)&&e13_add(&max,4090000,1000000));
    assert(max.gain>0);
    puts("E13 two-point legacy equivalence, sorted multipoint regression, gate/replacement, CRC/commit, extreme inputs PASS");
}
