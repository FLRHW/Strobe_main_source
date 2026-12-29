"""Native test of actual watchdog setup, progress gate and integration invariants.
Register mocks do not model oscillator timing or reset/pin electrical behaviour.
"""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
src=(root/"Core/Src/main.c").read_text()
body=src[src.index("static inline void watchdog_kick"):src.index("static inline void ext(")]
harness=r'''
#include <assert.h>
#include <stdio.h>
#include "e36_watchdog.h"
typedef struct {uint32_t KR,PR,RLR,WINR,SR;} IW;
static IW iw;
#define IWDG (&iw)
typedef struct {uint32_t APB1FZR1;} DBG;
static DBG dbg;
#define DBGMCU (&dbg)
#define DBGMCU_APB1FZR1_DBG_IWDG_STOP (1u<<12)
typedef struct {uint32_t CR1;} TIM;
static TIM tim;
#define TIM2 (&tim)
#define TIM_CR1_CEN 1u
typedef struct {uint32_t IDR;} GPIO;
static GPIO gpio;
#define GPIOA (&gpio)
#define LAMP_EN_Pin (1u<<11)
'''
tests=r'''
int main(void){
    dbg.APB1FZR1=~0u;
    watchdog_start();
    assert(iw.KR==0xaaaau&&iw.PR==1&&iw.RLR==999&&iw.WINR==4095);
    assert(dbg.APB1FZR1==(~0u&~DBGMCU_APB1FZR1_DBG_IWDG_STOP));
    assert(watchdog_safe());tim.CR1=1;assert(!watchdog_safe());
    tim.CR1=0;gpio.IDR=LAMP_EN_Pin;assert(!watchdog_safe());gpio.IDR=0;
    /* Full foreground completed, progressing scans -> refresh.
       A stuck scan count (even with time progressing) never refreshes. */
    E36Watchdog w={0,0};
    assert(!e36_watchdog_due(&w,9,512,true,false));
    assert(e36_watchdog_due(&w,10,512,true,false));
    for(uint32_t ms=11;ms<1000;ms++)assert(!e36_watchdog_due(&w,ms,512,true,false));
    assert(!e36_watchdog_due(&w,1000,1024,false,false));
    assert(e36_watchdog_due(&w,1000,1024,true,false));
    /* Diagnosed fault/drain may remain healthy only when inhibited safely. */
    assert(e36_watchdog_due(&w,1010,1024,false,true));
    assert(!e36_watchdog_due(&w,1020,1024,false,false));
    assert(e36_watchdog_due(&w,1030,1024,false,true));
    w=(E36Watchdog){UINT32_MAX-5u,UINT32_MAX-511u};
    assert(!e36_watchdog_due(&w,3,0,true,false));
    assert(e36_watchdog_due(&w,4,0,true,false));
    /* Nominal 250ms; oscillator worst-case interval 235..272ms. */
    assert((E36_IWDG_RELOAD+1u)*8u*1000u/34000u==235u);
    assert((E36_IWDG_RELOAD+1u)*8u*1000u/29500u==271u);
    puts("E36 actual register setup, foreground/scan progress, safe-fault and wrap PASS");
}
'''
# Integration guard: no ISR or flash polling feeds; only completed foreground
# loop, initialisation and bounded, physically inhibited persistence.
assert src.count("watchdog_kick();")==6
assert "if(e36_watchdog_due(&wdg,last_ms,frontier,!fault&&active_adc,\n                            fault&&watchdog_safe()))watchdog_kick();" in src
assert src.index("watchdog_start();")>src.index("LL_GPIO_SetPinMode(LAMP_EN_GPIO_Port")
assert src.index("watchdog_start();")<src.index("LL_PWR_DisableUCPDDeadBattery();SystemClock_Config();")
assert src.index("watchdog_kick();\n                ok=e26_save")>src.index("bool ok=adc_stop()&&watchdog_safe()")
assert "watchdog_kick" not in (root/"Core/Inc/e26_nv.h").read_text()
assert "watchdog_kick" not in (root/"Core/Inc/e13_nv.h").read_text()
assert "watchdog_kick" not in src[src.index("void ADC1_2_IRQHandler"):src.index("static int uart_start")]
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)/"main.c";p.write_text(harness+body+tests)
    exe=Path(tmp)/"test"
    for opt in ("-O0","-Os"):
        subprocess.run(["gcc",opt,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",
                        "-fsanitize=undefined","-I",str(root/"Core/Inc"),str(p),"-o",str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
