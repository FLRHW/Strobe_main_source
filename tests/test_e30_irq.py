"""Exercise actual collector watchdog handler and end-of-pulse logic with register mocks."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
src=(root/"Core/Src/main.c").read_text()
body=src[src.index("static inline void col_begin(void)"):src.index("/* Preserve E10 validated")]
harness=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "e03_sync.h"
#include "e29_collector.h"
#define ADC_ISR_AWD1 1u
#define ADC_IER_AWD1IE 1u
#define TIM_SR_UIF 1u
#define TIM_SR_CC1IF 2u
#define TIM_DIER_CC1IE 2u
#define LAMP_EN_Pin 1u
static struct {uint32_t ISR,IER;} adc;
static struct {uint32_t SR,ARR,CR1,CNT,CCR1,DIER;} tim2,tim3,tim4;
static struct {uint32_t CNDTR;} dma2;
static struct {uint32_t CYCCNT;} dwt;
static struct {uint32_t IDR;} gpio;
#define ADC2 (&adc)
#define TIM2 (&tim2)
#define TIM3 (&tim3)
#define TIM4 (&tim4)
#define DMA1_Channel2 (&dma2)
#define DWT (&dwt)
#define GPIOA (&gpio)
static struct {E25Settings settings;} limit_store;
static uint32_t outen,col_gate_open,col_result,col_gate_cycle,stop_requested,finished,natural_low;
static uint32_t high_arr,low_arr,rise_stamp,width_ticks_last,pin_bad,pin_lo_seen;
static uint16_t col_gate_scan,col_trip_raw,col_upper,dma[SYNC_WORDS];
static unsigned falls,stop_calls;
static void col_gate_off(void){adc.IER=adc.ISR=col_gate_open=0;}
static void col_stop_now(void){++stop_calls;stop_requested=finished=1;tim2.CR1=0;}
static void lamp_low(void){gpio.IDR=0;++falls;}
static void record_edge(uint32_t r,uint32_t lo,uint32_t hi,uint32_t plo,uint32_t phi,uint16_t count,uint32_t check){
    (void)lo;(void)hi;(void)plo;(void)phi;(void)count;(void)check;assert(!r&&!gpio.IDR);
}
''' + body + r'''
static void setup(uint32_t policy){
    limit_store.settings=(E25Settings){0,0,policy,10,100};
    outen=col_gate_open=adc.ISR=adc.IER=gpio.IDR=tim2.CR1=1;
    col_result=COL_INVALID; col_gate_cycle=0; dwt.CYCCNT=1000;
    stop_requested=finished=falls=stop_calls=pin_bad=pin_lo_seen=tim2.SR=natural_low=0;
    high_arr=1000;low_arr=5000;tim2.ARR=high_arr;rise_stamp=0;
    tim4.CNT=101;col_gate_scan=100;dma2.CNDTR=SYNC_WORDS-3*101;
    col_upper=10;col_trip_raw=UINT16_MAX;dma[302]=12;
}
int main(void){
    setup(4);col_gate_open=adc.ISR=0;tim2.CNT=0;tim2.DIER=0;
    high_arr=e29_gate_tick(100)+SYNC_TIMER_4US+50u;col_begin();
    assert(col_result==COL_INVALID&&tim2.CCR1==e29_gate_tick(100)&&(tim2.DIER&TIM_DIER_CC1IE));
    setup(4);col_gate_open=adc.ISR=0;tim2.CNT=51;tim2.DIER=0;
    high_arr=e29_gate_tick(100)+SYNC_TIMER_4US+50u;col_begin();
    assert(col_result==COL_INVALID&&!tim2.DIER);col_complete();assert(stop_calls==1);
    setup(4);col_gate_open=adc.ISR=0;tim2.CNT=0;tim2.DIER=0;
    high_arr=e29_gate_tick(100)+SYNC_TIMER_4US-1u;col_begin();
    assert(col_result==COL_NO_WINDOW&&!tim2.DIER);col_complete();assert(!stop_calls);
    setup(E30_COL_WARN);col_gate_open=adc.ISR=0;tim2.CNT=51;tim2.DIER=0;
    high_arr=e29_gate_tick(100)+SYNC_TIMER_4US+50u;col_begin();col_complete();
    assert(col_result==COL_INVALID&&!stop_calls);
    setup(E30_COL_WARN);ADC1_2_IRQHandler();
    assert(col_result==COL_TRIP&&col_trip_raw==12&&outen&&gpio.IDR&&tim2.ARR==high_arr&&!falls&&!stop_calls);
    assert(!adc.IER&&col_gate_open);
    /* Subsequent end-of-pulse evaluation must preserve latched trip. */
    adc.ISR=0;col_complete();assert(col_result==COL_TRIP&&!stop_calls&&!col_gate_open);
    setup(0);natural_low=1;ADC1_2_IRQHandler();
    assert(!natural_low); /* a collector-shortened low interval cannot be retimed */
    assert(col_result==COL_TRIP&&col_trip_raw==12&&!outen&&!gpio.IDR&&falls==1&&!stop_calls&&tim2.ARR==6001&&tim2.CR1);
    setup(4);ADC1_2_IRQHandler();
    assert(col_result==COL_TRIP&&col_trip_raw==12&&!outen&&falls==1&&stop_calls==1&&!tim2.CR1&&finished);
    setup(4);dma2.CNDTR+=3;ADC1_2_IRQHandler();
    assert(col_trip_raw==UINT16_MAX&&stop_calls==1); /* candidate predates gate */
    setup(4);dma[302]=10;ADC1_2_IRQHandler();
    assert(col_trip_raw==UINT16_MAX&&stop_calls==1); /* candidate not over threshold */
    setup(4);tim2.SR=TIM_SR_UIF;ADC1_2_IRQHandler();
    assert(!falls&&!stop_calls&&!adc.IER&&adc.ISR);col_complete();
    assert(col_result==COL_TRIP&&stop_calls==1);
    setup(0);stop_requested=1;ADC1_2_IRQHandler();
    assert(!tim2.CR1&&finished&&falls==1);
    puts("E30 actual watchdog IRQ and completion: WARN/LIMIT/DISARM and DMA candidate PASS");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)/"irq.c";p.write_text(harness)
    exe=Path(tmp)/"irq"
    subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror","-pedantic","-fsanitize=undefined","-I",str(root/"Core/Inc"),str(p),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
