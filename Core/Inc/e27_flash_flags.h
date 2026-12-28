#ifndef E27_FLASH_FLAGS_H
#define E27_FLASH_FLAGS_H
#include <stdbool.h>
#include <stdint.h>
/* STM32G4 RM0440: EOP is asserted only if EOPIE is enabled.
 * Caller masks IRQs before enabling EOPIE and clears the pending IRQ
 * after clearing EOP and disabling EOPIE. Never infer success from BSY alone. */
static inline uint32_t e27_flash_begin_cr(uint32_t cr){
    return cr|FLASH_CR_EOPIE;
}
static inline uint32_t e27_flash_end_cr(uint32_t cr){
    return cr&~(FLASH_CR_EOPIE|FLASH_CR_ERRIE);
}
static inline bool e27_flash_completed(bool ready,uint32_t cr,uint32_t sr,uint32_t errors){
    return ready&&(cr&FLASH_CR_EOPIE)&&(sr&FLASH_SR_EOP)&&!(sr&errors);
}
#endif
