#ifndef E26_NV_H
#define E26_NV_H
#include "e26_journal.h"
#include "e27_flash_flags.h"
extern const uint8_t _e26_nv_start[];
static E26Journal journal;
static bool e26_geometry(void){
    return e25_geometry()&&(uintptr_t)_e26_nv_start==E26_NV_START;
}
static uint32_t e26_address(unsigned page){return page?E25_NV_START:E26_NV_START;}
static bool e26_read_flash(void *ctx,unsigned page,unsigned slot,E26Record *r){
    (void)ctx;
    return e26_geometry()&&page<2u&&slot<E26_SLOTS&&nv_read_words(e26_address(page)+slot*sizeof *r,r->w,E26_WORDS);
}
static bool e26_unlock(void){
    if(!nv_wait())return false;
    if(FLASH->CR&FLASH_CR_LOCK){FLASH->KEYR=0x45670123u;FLASH->KEYR=0xcdef89abu;}
    FLASH->SR=NV_ERRORS|FLASH_SR_EOP;
    if(FLASH->CR&FLASH_CR_LOCK)return false;
    FLASH->CR=e27_flash_begin_cr(FLASH->CR);
    return true;
}
static bool e26_finish(void){
    bool ready=nv_wait();
    bool ok=e27_flash_completed(ready,FLASH->CR,FLASH->SR,NV_ERRORS);
    FLASH->SR=NV_ERRORS|FLASH_SR_EOP;return ok;
}
static void e26_lock(uint32_t mask){
    FLASH->CR=e27_flash_end_cr(FLASH->CR)|FLASH_CR_LOCK;
    NVIC_ClearPendingIRQ(FLASH_IRQn);__DSB();__ISB();__set_PRIMASK(mask);
}
static bool e26_erase_flash(void *ctx,unsigned page){
    (void)ctx;
    if(!e26_geometry()||page>1u)return false;
    uint32_t addr=e26_address(page),mask=__get_PRIMASK();__disable_irq();
    bool ok=e26_unlock();
    if(ok){
        FLASH->CR=(FLASH->CR&~(FLASH_CR_PNB|FLASH_CR_PG))|FLASH_CR_PER|
            (((addr-FLASH_BASE)/2048u)<<FLASH_CR_PNB_Pos);
        FLASH->CR|=FLASH_CR_STRT;ok=e26_finish();
        FLASH->CR&=~(FLASH_CR_PER|FLASH_CR_PNB);
    }
    e26_lock(mask);
    uint32_t w[16];
    for(unsigned off=0;ok&&off<2048u;off+=sizeof w){
        ok=nv_read_words(addr+off,w,16u);
        for(unsigned i=0;ok&&i<16u;++i)ok=w[i]==UINT32_MAX;
    }
    return ok;
}
static bool e26_program_flash(void *ctx,unsigned page,unsigned slot,const E26Record *r){
    (void)ctx;
    if(!e26_geometry()||page>1u||slot>=E26_SLOTS)return false;
    uint32_t addr=e26_address(page)+slot*sizeof *r,mask=__get_PRIMASK();__disable_irq();
    bool ok=e26_unlock();
    for(unsigned i=0;ok&&i<E26_WORDS;i+=2u){
        if(r->w[i]==UINT32_MAX&&r->w[i+1]==UINT32_MAX)continue;
        volatile uint32_t *dst=(volatile uint32_t *)(uintptr_t)(addr+i*4u);
        FLASH->CR|=FLASH_CR_PG;*dst=r->w[i];__ISB();dst[1]=r->w[i+1];__DSB();
        ok=e26_finish();FLASH->CR&=~FLASH_CR_PG;
    }
    e26_lock(mask);return ok;
}
static bool e26_available(void){return e26_geometry()&&journal.seq!=UINT32_MAX;}
static void e26_load(E13Config *c){
    E26Snapshot x={0};
    if(e26_geometry()&&e26_scan_journal(&journal,&x,e26_read_flash,0)){
        *c=x.config;limit_store.settings=x.limits;limit_store.valid=x.valid;
    }else{
        nv_load(c);cap_load(&c->cap);e25_load();
    }
    nv_slot=limit_store.next=journal.next[journal.page];
}
static bool e26_save(const E13Config *c,E25Settings setting,bool valid){
    E26Snapshot x={.config=*c,.limits=setting,.valid=valid};
    if(!e26_available()||!e26_append(&journal,&x,e26_read_flash,e26_erase_flash,e26_program_flash,0))return false;
    nv_slot=limit_store.next=journal.next[journal.page];
    limit_store.settings=x.limits;limit_store.valid=x.valid;return true;
}
#endif
