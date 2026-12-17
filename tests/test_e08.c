#include <assert.h>
#include <stdio.h>
#include "e08_apply.h"
#include "e03_sync.h"
#include "strobe_request.h"
int main(void){
    for(unsigned profile=1;profile<=4;++profile){
        SWRequest r=SW_REQUEST_INITIAL;uint32_t mask=0,commits=0,changes=0;
        SyncPlan current={0};
        const uint32_t peer=link_boot(profile,1),local=link_boot(profile,0);
        for(uint32_t serial=1;serial<=140;++serial){
            E07Tuple t;uint32_t id=e08_case(profile,serial,&t);
            SWFrame f={.type=SW_SETTINGS,.boot=peer};
            e07_settings(f.p,id,local,t);
            uint8_t action=sw_request(&r,local,&f);
            assert(action!=SR_DROP);
            if(action==SR_STAGE){
                assert(r.pending==id&&r.result==1);
                uint32_t config[4]={e07_limited(t),t.f,t.v,t.c};
                SyncPlan plan;
                assert(sync_plan(t.f,config[0],&plan));
                /* Model the actual timer publication at the next rising
                   boundary, not the old force-update path. */
                if(current.high!=plan.high||current.low!=plan.low){
                    assert(plan.period==(plan.high+plan.low+2u)*4u);
                    assert(plan.width==(plan.high+1u)*4u);
                    current=plan;++changes;
                }
                sw_request_configured(&r,config);++commits;
            }
            uint8_t p[110]={0};sw_request_report(&r,p);
            uint32_t got=e08_ack_mask(p,peer,profile);
            assert(got==(1u<<((serial-1u)/20u)));mask|=got;
            SWFrame tele={.type=SW_TELEMETRY};memcpy(tele.p,p,sizeof p);
            LinkReceive rx;link_receive_reset(&rx);
            assert(link_receive_data(&rx,&tele,profile));
        }
        assert(mask==127u&&commits==4u&&changes==(profile==4u?1u:3u));
        E08Timing a={.applied_mask=15,.commits=4,.timing_changes=changes,
            .width_checked=400,.period_checked=399,.base_pulses=profile==4u?400u:300u,
            .alternate_pulses=profile==4u?0u:100u,.last_id=4};
        assert(e08_timing_ok(&a,profile,400));
        a.width_bad=1;assert(!e08_timing_ok(&a,profile,400));a.width_bad=0;
        a.period_bad=1;assert(!e08_timing_ok(&a,profile,400));a.period_bad=0;
        a.commits=3;assert(!e08_timing_ok(&a,profile,400));
    }
    puts("E08 all four actual-plan fixture scenarios, transaction masks and timing gates PASS");
    return 0;
}
