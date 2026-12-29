/* Native-only feasibility arithmetic, NOT a hardware driver.
 * 16-bit TIM1 PWM2, CCR=1, ARR=pulse counts (upcounter ends at ARR+1).
 * 32-bit TIM2 would independently govern trigger period. Actual routing,
 * rearming, polarity, fault/edge/ADC association are not proven here. */
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
int main(void){
    uint32_t worst=0,ww=0,maxps=0,worst_simple=0,ws=0;
    for(uint32_t w=10;w<=800000;w++){
        uint32_t ticks=170u*w, d=(ticks+65534u)/65535u;
        uint32_t best=UINT32_MAX,chosen=0;
        for(uint32_t s=d;s<d+128u;s++){
            uint32_t c=(ticks+s/2u)/s;
            if(c>65535u||!c)continue;
            uint32_t p=c*s,e=p>ticks?p-ticks:ticks-p;
            if(s==d&&e>worst_simple){worst_simple=e;ws=w;}
            if(e<best){best=e;chosen=s;}
            if(!best)break;
        }
        assert(chosen&&chosen<=65536u&&best<=170u); /* <= 1 us arithmetic error */
        if(best>worst){worst=best;ww=w;}
        if(chosen>maxps)maxps=chosen;
    }
    printf("TIM1 width-only study: simple rounding max %u ticks at %u us; adaptive max %u ticks at %u us; max divisor %u\n",
           worst_simple,ws,worst,ww,maxps);
    assert(worst<=92u);
}
