#include "strobe_request.h"
#include <assert.h>
#include <stdio.h>
static SWFrame settings(uint32_t boot,uint32_t target,uint32_t id,uint32_t width,uint16_t freq,uint16_t supply){
    SWFrame f={.type=SW_SETTINGS,.boot=boot};sw_put32(f.p,id);sw_put32(f.p+4,target);sw_put32(f.p+8,width);sw_put16(f.p+12,freq);sw_put16(f.p+14,supply);return f;
}
int main(void){
    SWRequest r=SW_REQUEST_INITIAL;
    SWFrame f=settings(3,7,1,8000,10000,600);
    assert(sw_request(&r,8,&f)==SR_DROP&&r.last==0);
    assert(sw_request(&r,7,&f)==SR_STAGE&&r.pending==1&&r.result==1);
    assert(sw_request(&r,7,&f)==SR_HEARTBEAT&&r.pending==1);
    uint32_t actual[3]={5000,10000,600};sw_request_configured(&r,actual);
    assert(r.configured_id==1&&r.result==3&&r.limited&&r.pending==0);
    uint8_t p[110]={0};sw_request_report(&r,p);
    assert(sw_get32(p)==3&&sw_get32(p+4)==1&&sw_get32(p+8)==1&&sw_get32(p+12)==5000&&p[20]==3&&p[22]==0);
    assert(sw_request(&r,7,&f)==SR_HEARTBEAT&&r.result==3);
    f=settings(3,7,1,7000,10000,600);
    assert(sw_request(&r,7,&f)==SR_REJECT&&r.result==6&&r.configured[0]==5000);
    f=settings(3,7,2,9,10000,600);
    assert(sw_request(&r,7,&f)==SR_REJECT&&r.result==4&&r.last==1);
    f=settings(4,7,1,20,100,600);
    assert(sw_request(&r,7,&f)==SR_STAGE&&r.peer==4&&r.configured_id==0&&r.configured[0]==5000);
    uint32_t defaults[3]={20,100,600};sw_request_configured(&r,defaults);assert(r.result==2);
    f=settings(4,7,0xffffffffu,20,100,600);assert(sw_request(&r,7,&f)==SR_REJECT);
    f=settings(5,7,0xffffffffu,20,100,600);assert(sw_request(&r,7,&f)==SR_STAGE);
    f=settings(5,7,1,20,100,600);assert(sw_request(&r,7,&f)==SR_STAGE);
    assert(sw_request(&r,0,&f)==SR_DROP);
    puts("Main request transaction tests passed");return 0;
}
