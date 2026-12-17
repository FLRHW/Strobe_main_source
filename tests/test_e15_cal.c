#include "e13_cal.h"
#include "e15_arm.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 E13Config c={.cap=5,.mask=7,.generation=1,.izero=125,.ihigh=62125,.iref=10000},d;
 for(unsigned k=0;k<2;++k){
  E13Fit *f=&c.fit[k];assert(e13_add(f,33,0));
  for(unsigned i=1;i<=9;++i)assert(e13_add(f,400000*i+17,110000*i));
  assert(f->n==10&&!e13_add(f,3850000,995000));assert(e13_add(f,400001,110000)&&f->n==10);
  uint32_t v,prev=0;
  for(unsigned i=0;i<10;++i)assert(e13_scale(f,f->p[i].raw,&v)&&v==f->p[i].mv);
  for(unsigned x=0;x<3600001;x+=1000){assert(e13_scale(f,x,&v)&&v>=prev);prev=v;}
  assert(!e13_scale(f,4095000,&v));
 }
 for(unsigned x=0;x<=4090000;x+=37){uint32_t q=e15_raw(e15_q4(x));assert((q>x?q-x:x-q)<=32);}
 assert(!e13_add(&c.fit[0],400000,110001));
 E13Record r,bad;assert(sizeof r==128);
 assert(e13_encode(&r,&c)&&e13_decode(&r,&d)&&!memcmp(&c,&d,sizeof c));
 for(unsigned i=0;i<E13_NV_WORDS;++i){bad=r;bad.word[i]^=1;assert(!e13_decode(&bad,&d));}
 assert(e15_current_ma(62125,125,62125,10000)==10000);
 assert(e15_current_ma(273125,125,0,0)==44000);
 assert(!e15_current_gain_valid(125,62125,30000));
 c.ihigh=c.iref=0;assert(e13_encode(&r,&c)&&e13_decode(&r,&d)&&!memcmp(&c,&d,sizeof c));
 E15Arm a={0};assert(!e15_confirm(&a,1,2,3,0,true));
 assert(e15_prepare(&a,1,2,3,0,true));assert(!e15_confirm(&a,1,3,3,1,true));
 assert(!e15_confirm(&a,1,2,3,1,true));assert(e15_prepare(&a,1,2,4,0,true));e15_enter(&a);
 assert(!e15_confirm(&a,1,2,4,1,true));assert(!e15_prepare(&a,1,2,5,1,true));
 e15_exit(&a);assert(!e15_confirm(&a,1,2,4,1,true));
 assert(e15_prepare(&a,1,2,6,0,true));assert(!e15_confirm(&a,1,2,6,30000,true));
 assert(e15_prepare(&a,1,2,7,UINT32_MAX-50,true));assert(e15_confirm(&a,1,2,7,20,true));
 assert(!e15_confirm(&a,1,2,7,21,true));assert(!e15_prepare(&a,1,2,8,0,false));
 assert(e15_prepare(&a,1,2,9,0,true));e15_revoke(&a);assert(!e15_confirm(&a,1,2,9,1,true));
 puts("E15 compact 128B record, Q4, interpolation, current, CRC, single-use interlock PASS");
}
