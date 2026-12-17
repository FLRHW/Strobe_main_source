#include <assert.h>
#include <stdio.h>
#include "e07_shadow.h"
#include "strobe_request.h"
int main(void){
    SWRequest r=SW_REQUEST_INITIAL;
    const uint32_t peer=link_boot(1,1),local=link_boot(1,0);
    E07Tuple actual={20,100,600,400};
    uint32_t mask=0;
    for(uint32_t serial=1;serial<=140;++serial){
        E07Tuple t;uint32_t id=e07_case(serial,&t);
        if(!id){id=4;t=actual;}
        SWFrame f={.type=SW_SETTINGS,.boot=peer};
        e07_settings(f.p,id,local,t);
        uint8_t action=sw_request(&r,local,&f);
        assert(action!=SR_DROP);
        if(action==SR_STAGE){
            uint32_t config[4]={e07_limited(t),t.f,t.v,t.c};
            sw_request_configured(&r,config);
        }
        uint8_t p[110]={0};sw_request_report(&r,p);
        uint32_t got=e07_ack_mask(p,peer,serial>120?4u:0u,actual);
        assert(got==(1u<<((serial-1u)/20u)));
        mask|=got;
        SWFrame tele={.type=SW_TELEMETRY};memcpy(tele.p,p,sizeof p);
        LinkReceive rx;link_receive_reset(&rx);
        assert(link_receive_data(&rx,&tele,1));
        tele.p[26]=1;assert(!link_receive_data(&rx,&tele,1));
    }
    assert(mask==127u);
    puts("E07 all seven shadow settings scenarios and telemetry validity PASS");
    return 0;
}
