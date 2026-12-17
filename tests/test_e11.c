#include "e11_cal.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    E11Fit bus={12,800012,600000},col={33,720033,600000};
    uint32_t v;
    assert(e11_fit_valid(bus)&&e11_fit_valid(col));
    assert(e11_scale(bus,400012,&v)&&v==300000);
    assert(e11_scale(col,360033,&v)&&v==300000);
    assert(e11_scale(bus,0,&v)&&v==0);
    assert(!e11_scale(bus,4095000,&v));
    assert(!e11_fit_valid((E11Fit){0,12,600000}));
    assert(e11_capture_valid(12,2u<<16,0));
    assert(!e11_capture_valid(12,2u<<16,600000));
    assert(e11_capture_valid(800012,(801u<<16)|799u,600000));
    assert(!e11_capture_valid(2000000,(4095u<<16)|1999u,600000));
    assert(!e11_capture_valid(800012,(920u<<16)|700u,600000));
    E11Config c={.cap=432,.mask=5,.generation=1,.fit={bus,col}},out={0};
    E11Record r,corrupt;assert(e11_encode(&r,&c)&&e11_decode(&r,&out));
    assert(!memcmp(&c,&out,sizeof c));
    for(unsigned i=0;i<E11_NV_WORDS;++i){corrupt=r;corrupt.word[i]^=1;assert(!e11_decode(&corrupt,&out));}
    corrupt=r;corrupt.word[15]=UINT32_MAX;assert(!e11_decode(&corrupt,&out));
    c.cap=60001;assert(!e11_encode(&r,&c));c.cap=400;c.mask=0;c.generation=2;
    assert(e11_encode(&r,&c)&&e11_decode(&r,&out)&&out.cap==400&&!out.mask);
    puts("E11 independent fit, quality gates, bounds, CRC and torn-commit rejection PASS");
}
