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
static bool e25_save(E25Settings x){
    E25Record r,back;unsigned slot=limit_store.next;
    uint32_t addr=E25_NV_START+slot*sizeof r;
    if(!e25_geometry()||slot>=E25_NV_SLOTS||!e25_record_encode(&r,x)||!nv_wait()||
       !nv_read_words(addr,back.w,E25_NV_WORDS)||!e25_blank(&back))return false;
    ++limit_store.next;
    bool ok=true;uint32_t mask=__get_PRIMASK();__disable_irq();
    if(FLASH->CR&FLASH_CR_LOCK){FLASH->KEYR=0x45670123u;FLASH->KEYR=0xcdef89abu;}
    if(FLASH->CR&FLASH_CR_LOCK)ok=false;
    FLASH->SR=NV_ERRORS|FLASH_SR_EOP;
    for(unsigned i=0;ok&&i<E25_NV_WORDS;i+=2){
        volatile uint32_t *dst=(volatile uint32_t *)(uintptr_t)(addr+4u*i);
        FLASH->CR|=FLASH_CR_PG;*dst=r.w[i];__ISB();dst[1]=r.w[i+1];__DSB();
        ok=nv_wait()&&!(FLASH->SR&NV_ERRORS)&&(FLASH->SR&FLASH_SR_EOP);
        FLASH->CR&=~FLASH_CR_PG;FLASH->SR=NV_ERRORS|FLASH_SR_EOP;
    }
    FLASH->CR|=FLASH_CR_LOCK;NVIC_ClearPendingIRQ(FLASH_IRQn);__set_PRIMASK(mask);
    E25Settings decoded;
    ok=ok&&nv_read_words(addr,back.w,E25_NV_WORDS)&&!memcmp(&r,&back,sizeof r)&&e25_record_decode(&back,&decoded);
    limit_store.valid=ok;
    if(ok)limit_store.settings=decoded;
    return ok;
}
#endif
