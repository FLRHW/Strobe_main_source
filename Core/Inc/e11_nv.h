#ifndef E11_NV_H
#define E11_NV_H
#include "e11_cal.h"
/* Dedicated last 2 KiB, append-only; never erase in firmware. A full page
 * rejects saves until deliberately erased by a maintenance operation.
 * Programming only while acquisition and lamp timers are stopped. */
extern const uint8_t _e11_nv_start[],_e11_nv_end[];
#define E11_NV_START 0x0800f800u
#define E11_NV_END 0x08010000u
_Static_assert(sizeof(E11Record)*E11_NV_SLOTS==2048u,"journal geometry");
static volatile bool nv_reading,nv_read_error;
static uint32_t nv_slot;
static bool nv_geometry(void){
    return (uintptr_t)_e11_nv_start==E11_NV_START&&(uintptr_t)_e11_nv_end==E11_NV_END&&
        *(const volatile uint16_t *)FLASHSIZE_BASE==64u;
}
bool e11_nv_ecc_nmi(void){
    uint32_t e=FLASH->ECCR,off=e&FLASH_ECCR_ADDR_ECC;
    if(!nv_reading||!(e&FLASH_ECCR_ECCD)||(e&FLASH_ECCR_SYSF_ECC)||
        (RCC->CIFR&RCC_CIFR_CSSF)||off<E11_NV_START-FLASH_BASE||off>=E11_NV_END-FLASH_BASE)return false;
    nv_read_error=true;FLASH->ECCR=(e&FLASH_ECCR_ECCIE)|FLASH_ECCR_ECCD|FLASH_ECCR_ECCC;__DSB();return true;
}
static bool nv_read(unsigned slot,E11Record *r){
    if(slot>=E11_NV_SLOTS||!nv_geometry())return false;
    uint32_t saved=FLASH->ACR&FLASH_ACR_DCEN;
    if(saved){FLASH->ACR&=~FLASH_ACR_DCEN;FLASH->ACR|=FLASH_ACR_DCRST;FLASH->ACR&=~FLASH_ACR_DCRST;}
    nv_read_error=(FLASH->ECCR&(FLASH_ECCR_ECCD|FLASH_ECCR_ECCC))!=0;
    if(!nv_read_error){
        volatile const uint32_t *src=(volatile const uint32_t *)(uintptr_t)(E11_NV_START+slot*sizeof *r);
        nv_reading=true;__DMB();
        for(unsigned i=0;i<E11_NV_WORDS&&!nv_read_error;++i){
            r->word[i]=src[i];__DSB();uint32_t e=FLASH->ECCR;
            if(e&FLASH_ECCR_ECCC){uint32_t off=e&FLASH_ECCR_ADDR_ECC;
                if(!(e&FLASH_ECCR_SYSF_ECC)&&off>=E11_NV_START-FLASH_BASE&&off<E11_NV_END-FLASH_BASE)
                    FLASH->ECCR=(e&FLASH_ECCR_ECCIE)|FLASH_ECCR_ECCC;
                nv_read_error=true;
            }
        }
        __DMB();nv_reading=false;
    }
    if(saved)FLASH->ACR|=FLASH_ACR_DCEN;
    return !nv_read_error;
}
static bool nv_blank(const E11Record *r){for(unsigned i=0;i<E11_NV_WORDS;++i)if(r->word[i]!=UINT32_MAX)return false;return true;}
static void nv_load(E11Config *c){
    nv_slot=E11_NV_SLOTS;if(!nv_geometry())return;
    nv_slot=0;
    for(unsigned i=0;i<E11_NV_SLOTS;++i){
        E11Record r;E11Config v;
        if(!nv_read(i,&r)){nv_slot=i+1u;continue;}
        if(nv_blank(&r))continue;
        nv_slot=i+1u;
        if(e11_decode(&r,&v)&&v.generation>c->generation)*c=v;
    }
}
#define NV_ERRORS (FLASH_SR_OPERR|FLASH_SR_PROGERR|FLASH_SR_WRPERR|FLASH_SR_PGAERR|FLASH_SR_SIZERR|FLASH_SR_PGSERR|FLASH_SR_MISERR|FLASH_SR_FASTERR|FLASH_SR_RDERR|FLASH_SR_OPTVERR)
static bool nv_wait(void){
    uint32_t start=DWT->CYCCNT;
    while(FLASH->SR&FLASH_SR_BSY)if(DWT->CYCCNT-start>15000000u)return false;
    return true;
}
static bool nv_save(const E11Config *c){
    E11Record r,blank,verify;E11Config decoded;
    if(!nv_geometry()||nv_slot>=E11_NV_SLOTS||!e11_encode(&r,c)||!nv_read(nv_slot,&blank)||!nv_blank(&blank)||!nv_wait())return false;
    unsigned slot=nv_slot++;bool ok=true;uint32_t mask=__get_PRIMASK();__disable_irq();
    if(FLASH->CR&FLASH_CR_LOCK){FLASH->KEYR=0x45670123u;FLASH->KEYR=0xcdef89abu;}
    if(FLASH->CR&FLASH_CR_LOCK)ok=false;
    FLASH->SR=NV_ERRORS|FLASH_SR_EOP;
    for(unsigned i=0;ok&&i<E11_NV_WORDS;i+=2){
        if(r.word[i]==UINT32_MAX&&r.word[i+1]==UINT32_MAX)continue;
        volatile uint32_t *dst=(volatile uint32_t *)(uintptr_t)(E11_NV_START+slot*sizeof r+i*4u);
        FLASH->CR|=FLASH_CR_PG|FLASH_CR_EOPIE|FLASH_CR_ERRIE;*dst=r.word[i];__ISB();dst[1]=r.word[i+1];__DSB();
        ok=nv_wait()&&!(FLASH->SR&NV_ERRORS)&&(FLASH->SR&FLASH_SR_EOP);
        FLASH->CR&=~(FLASH_CR_PG|FLASH_CR_EOPIE|FLASH_CR_ERRIE);FLASH->SR=NV_ERRORS|FLASH_SR_EOP;
    }
    FLASH->CR|=FLASH_CR_LOCK;NVIC_ClearPendingIRQ(FLASH_IRQn);__set_PRIMASK(mask);
    return ok&&nv_read(slot,&verify)&&e11_decode(&verify,&decoded)&&!memcmp(&verify,&r,sizeof r);
}
#endif
