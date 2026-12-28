/* Simulated G4 status model. Deliberately model the EOPIE dependency. */
#include <assert.h>
#include <stdio.h>
#define FLASH_CR_EOPIE (1u<<24)
#define FLASH_CR_ERRIE (1u<<25)
#define FLASH_SR_EOP 1u
#define MOCK_ERR (1u<<3)
#include "e27_flash_flags.h"
int main(void){
    uint32_t cr=0;
    for(unsigned operation=0;operation<2;++operation){ /* doubleword/erase */
        uint32_t sr=0;
        assert(!e27_flash_completed(true,cr,sr,MOCK_ERR));
        /* In G4, successful physical operation without EOPIE leaves EOP clear. */
        cr=e27_flash_begin_cr(cr);
        assert(cr&FLASH_CR_EOPIE);
        sr=(cr&FLASH_CR_EOPIE)?FLASH_SR_EOP:0;
        assert(e27_flash_completed(true,cr,sr,MOCK_ERR));
        assert(!e27_flash_completed(false,cr,sr,MOCK_ERR));
        assert(!e27_flash_completed(true,cr,sr|MOCK_ERR,MOCK_ERR));
        assert(!e27_flash_completed(true,cr,0,MOCK_ERR));
        cr=e27_flash_end_cr(cr|FLASH_CR_ERRIE);
        assert(!(cr&(FLASH_CR_EOPIE|FLASH_CR_ERRIE)));
        assert(!e27_flash_completed(true,cr,sr,MOCK_ERR));
    }
    puts("E27 flash EOPIE and completion/error gating PASS");
}
