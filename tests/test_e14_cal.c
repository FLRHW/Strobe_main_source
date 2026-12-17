#include "e13_cal.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 E13Config c={.cap=5,.mask=5,.generation=4},d;
 E13Fit *b=&c.fit[0],*l=&c.fit[1];uint32_t v;
 const E13Point bp[]={{33,0},{773627,208400},{1638605,430700},{2440920,633000}},lp[]={{0,0},{823414,208400},{1715908,430700},{2541333,633000}};
 for(unsigned i=0;i<4;++i){assert(e13_add(b,bp[i].raw,bp[i].mv));assert(e13_add(l,lp[i].raw,lp[i].mv));}
 assert(b->gain==273684&&b->maxerr==6488&&l->gain==262053&&l->maxerr==2618);
 for(unsigned i=0;i<4;++i){assert(e13_scale(b,bp[i].raw,&v)&&v==bp[i].mv);assert(e13_scale(l,lp[i].raw,&v)&&v==lp[i].mv);}
 assert(e13_scale(b,1206116,&v)&&v==319550);
 assert(e13_scale(b,0,&v)&&v==0);assert(!e13_scale(b,4095000,&v));
 uint32_t old[32]={E13_OLD_MAGIC,4,5,5,4,4};
 for(unsigned i=0;i<4;++i){old[6+2*i]=bp[i].raw;old[7+2*i]=bp[i].mv;old[14+2*i]=lp[i].raw;old[15+2*i]=lp[i].mv;}
 old[30]=e11_crc(old,30);old[31]=0xa13ca13cu;
 assert(e14_import13(old,&d)&&!memcmp(&c,&d,sizeof c));
 E13Fit f={0};assert(e13_add(&f,0,0));
 for(unsigned i=1;i<=9;++i)assert(e13_add(&f,400000*i,110000*i));
 assert(f.n==10&&!e13_add(&f,3850000,995000));assert(e13_add(&f,400001,110000)&&f.n==10);
 for(unsigned i=0;i<10;++i)assert(e13_scale(&f,f.p[i].raw,&v)&&v==f.p[i].mv);
 uint32_t prev=0;for(unsigned x=0;x<3600001;x+=1000){assert(e13_scale(&f,x,&v)&&v>=prev);prev=v;}
 c.fit[0]=f;c.generation=5;
 E13Record r,bad;assert(sizeof r==256);
 assert(e13_encode(&r,&c)&&e13_decode(&r,&d)&&!memcmp(&c,&d,sizeof c));
 for(unsigned i=0;i<E13_NV_WORDS;++i){bad=r;bad.word[i]^=1;assert(!e13_decode(&bad,&d));}
 E11Config legacy={.cap=5,.mask=5,.generation=3,.fit={{7,218412,60500},{4,237061,60500}}};E11Record er;
 assert(e11_encode(&er,&legacy)&&e13_import(&er,&d));
 for(unsigned i=0;i<4095;++i){uint32_t a=0,b=0;bool x=e11_scale(legacy.fit[0],1000*i,&a),y=e13_scale(&d.fit[0],1000*i,&b);assert(x==y&&(!x||a==b));}
 E13Fit worst={0};assert(e13_add(&worst,0,0));for(unsigned i=1;i<10;++i)assert(e13_add(&worst,4000000+(i-1)*10000,900000+i*10000));
 assert(worst.gain>0);
 puts("E14 10-point monotonic interpolation, E13 migration, exact legacy equivalence, CRC, overflow PASS");
}
