/* Host-only replay of recorded ADC data, plus adversarial tail cases. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "e41_tail.h"
#include "e41_capture_fixture.h"
static E13Config config(void){
    E13Config c={.cap=2,.mask=7,.generation=2,
        .fit={{.n=10,.p={{0,0},{648250,164900},{789438,200700},{1049813,266500},{1317438,333400},{1533688,387200},{1788625,450700},{2035625,511900},{2579625,646000},{3210250,801000}}},
              {.n=10,.p={{0,0},{650625,164900},{792438,200700},{1054188,266500},{1323063,333400},{1540438,387200},{1796438,450700},{2044625,511900},{2591250,646000},{3225188,801000}}}}};
    assert(e13_fit(&c.fit[0])&&e13_fit(&c.fit[1]));return c;
}
int main(void){
    E13Config c=config();E17Scales s;e17_prepare(&s,&c);assert(s.valid);
    unsigned sum_old=0,sum_new=0,sum_cap=0,sum_post=0;
    for(unsigned k=0;k<sizeof capture/sizeof *capture;++k){
        const unsigned n=capture[k].n,total=capture[k].total;
        uint16_t ring[128][3]={0};uint32_t start=UINT32_MAX-4u;
        for(unsigned i=0;i<total;++i)memcpy(ring[(start+i)&127u],capture[k].rows[i],sizeof ring[0]);
        E17Integral a={0};uint16_t peak=0;
        for(unsigned i=0;i<n;++i){
            uint16_t (*v)[3]=&ring[(start+i)&127u];
            e33_integrate(&a,&s,v,1u,0u);
            if((*v)[1]>peak)peak=(*v)[1];
        }
        uint32_t old,new;assert(e17_integral_mj(&a,&old));
        uint16_t vce=a.vce_peak;
        E41Tail t=e41_tail(&a,&s,ring,127u,start+n,total-n,peak);
        assert(t.tail_ok&&t.post_ok&&t.n>=10u&&t.n<=13u);
        assert(a.vce_peak==vce&&a.n==n+t.n&&!a.bad);
        assert(e17_integral_mj(&a,&new));
        E16Measure m=e16_measure(&c,capture[k].pre,t.post,t.peak,0,n,true);
        assert(e32_energy_protection_valid(&m));
        assert(new>old&&new>=135&&new<=143&&m.energy_mj>=141&&m.energy_mj<=147);
        sum_old+=old;sum_new+=new;sum_cap+=m.energy_mj;sum_post+=m.post_dv;
    }
    printf("E41 recorded 14 pulses: old IV %.1f mJ, extended %.1f mJ, CAP %.1f mJ, residual %.1f V\n",
           sum_old/14.,sum_new/14.,sum_cap/14.,sum_post/140.);
    uint16_t r[64][3]={0};E17Integral a={0};
    for(unsigned k=0;k<64;++k){r[k][0]=500;r[k][1]=100;r[k][2]=10;}
    E41Tail t=e41_tail(&a,&s,r,63,0,52,0);assert(!t.tail_ok&&t.post_ok&&a.bad);
    a=(E17Integral){0};t=e41_tail(&a,&s,r,63,0,3,0);assert(!t.tail_ok&&!t.post_ok);
    for(unsigned k=4;k<64;++k)r[k][1]=0;
    r[3][1]=0;r[4][1]=100; /* one short crossing must not terminate */
    r[8][0]=0; /* isolated bus spike must not become residual */
    a=(E17Integral){0};t=e41_tail(&a,&s,r,63,0,52,0);
    assert(t.tail_ok&&t.n==5&&t.peak==100&&t.post_ok&&t.post==500);
    r[2][1]=4095;a=(E17Integral){0};t=e41_tail(&a,&s,r,63,0,52,0);assert(!t.tail_ok&&a.bad);
    for(unsigned k=0;k<64;++k){r[k][0]=4095;r[k][1]=0;}
    a=(E17Integral){0};t=e41_tail(&a,&s,r,63,0,52,0);assert(t.tail_ok&&!t.post_ok&&a.bad);
    puts("E41 tail: rollover, spike rejection, short window, nonconvergence, saturation and VCE isolation PASS");
}
