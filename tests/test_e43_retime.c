#include <assert.h>
#include <stdint.h>
#include "e43_retime.h"
int main(void){
    /* 0.05 Hz -> 1 Hz; 20 us pulse retained until next rise. */
    assert(e43_low_arr(849,849,42499149,0)==42499149);
    /* New deadline already passed; schedule a bounded future hardware update. */
    assert(e43_low_arr(849,849,42499149,50000000)==50000128);
    /* Old wide pulse, new short period: preserve at least old high time. */
    assert(e43_low_arr(33999999,424,212074,0)==33999999);
    /* New slower rate; deadline moves later, not an extra edge. */
    assert(e43_low_arr(849,849,849999149,10)==849999149);
    /* Exhaust representative old and new plans and elapsed low intervals. */
    uint32_t hs[]={424,849,425000,33999999};
    for(unsigned i=0;i<4;i++)for(unsigned j=0;j<4;j++)
      for(uint32_t elapsed=0;elapsed<1000000000u;elapsed+=100000003u){
        uint32_t h=hs[i],nh=hs[j],nl=2*nh;
        uint32_t arr=e43_low_arr(h,nh,nl,elapsed);
        assert(arr>=h&&arr>=elapsed+128u);
        assert((uint64_t)h+arr+2u>=(uint64_t)nh+nl+2u);
      }
    return 0;
}
