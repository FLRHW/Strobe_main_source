#ifndef E25_NV_H
#define E25_NV_H
#include "e25_limits.h"
extern const uint8_t _limit_nv_start[],_limit_nv_end[];
#define E25_NV_END CAP_NV_START
#define E25_NV_SLOTS ((E25_NV_END-E25_NV_START)/sizeof(E25Record))
static E25Journal limit_store;
static bool e25_geometry(void){
    return cap_geometry()&&(uintptr_t)_limit_nv_start==E25_NV_START&&(uintptr_t)_limit_nv_end==E25_NV_END;
}
static void e25_load(void){
    limit_store=(E25Journal){.next=E25_NV_SLOTS};
    if(!e25_geometry())return;
    limit_store=(E25Journal){.valid=true};
    for(unsigned i=0;i<E25_NV_SLOTS;++i){
        E25Record r;
        bool ok=nv_read_words(E25_NV_START+i*sizeof r,r.w,E25_NV_WORDS);
        e25_scan(&limit_store,i,ok,&r);
    }
}
#endif
