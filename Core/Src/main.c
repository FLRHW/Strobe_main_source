/* E17AB2: physical PA11 after explicit interlock; logic-only bench; no supply control. */
#include "main.h"
#include "e03_sync.h"
#include "e04_load.h"
#include "e36_watchdog.h"
#pragma GCC push_options
#pragma GCC optimize ("O2")
#include "e13_live.h"
#include "e19_diag.h"
#include "e39_contract.h"
#include "e20_recovery.h"
#include "e23_tx_pipe.h"
#include "e26_tx.h"
#include "e13_nv.h"
#include "e25_nv.h"
#include "e26_nv.h"
#include "e15_arm.h"
#include "e16_measure.h"
#include "e17_measure.h"
#include "e41_tail.h"
#include "e43_retime.h"
#include "e29_collector.h"
#include "e09_live.h"
#include "strobe_request.h"
#define LINK_RX_N 512u
#include "e05b_dma.h"

#pragma GCC pop_options

void SystemClock_Config(void);
static void MX_ADC2_Init(void);
void sync_tim2_irq(void);
enum {S_PENDING=0,S_RUNNING=1,S_PASS=2,S_PLAN=3,S_INIT=4,S_ADC_OVR=5,
      S_DMA=6,S_LATE=7,S_TIMEOUT=8,S_COUNT=9,S_EDGE=10,S_WINDOW=11,
      S_PIN=12,S_RATE=13,S_WORK=14,S_UART=15,S_RX=16,S_CAPTURE=17,S_LINK=18};
#define WAVE_QCAP 16u
#define S_TIMEOUT_TICKS (SYNC_CLOCK/5u)
typedef struct {uint32_t boundary;uint8_t rising,col;uint16_t trip_raw;} EdgeEvent;
typedef struct {uint8_t type,kind,n,data[SW_MAX_PAYLOAD];} TxFrame;
typedef struct {uint32_t head,tail,capacity;TxFrame *q;} TxQueue;
static WorkStats work;
static SWRequest shadow;
static volatile E09Apply timing;
static E10Control ctl;
static E10Clock clock_ms;
static uint32_t diag_rx[8],reset_csr,disarm_reason,disarm_ms,disarm_pulses,next_linkdiag;
static uint32_t cap_candidate,cap_since,rx_uptime;
static E20Recovery rx_recovery;
static uint32_t fault,link_epoch,stop_target,history_ready,raw_blocks,raw_serial;
static uint32_t raw_mean[3],raw_minmax[3],last_raw_n,raw_valid,rx_total_errors;
static uint32_t last_ms,metrics_id;
static volatile uint32_t period_valid,width_ticks_last,period_ticks_last;
static uint32_t pulse_ms,cal_pending,cal_wait,cal_id,cal_mask,cal_ref,cal_serial;
static uint8_t cal_result[64];
static E13Config nv={.cap=SW_CAP_DEFAULT},nv_next;
static E13Fit candidate[2];
static uint32_t izero,ihigh,iref;
static E15Arm arm;
static uint32_t fit_turn,fit_chunk;
static uint32_t zero_mask,preview_mask,preview_id,save_pending,save_result,nv_serial;
static uint32_t raw_ms,scale_mask,scaled[2];
static volatile uint32_t pin_hi_seen,pin_lo_seen,pin_bad;
static void clear_preview(void){zero_mask=preview_mask=preview_id=0;memset(candidate,0,sizeof candidate);izero=ihigh=iref=0;}

static void inhibit(uint32_t target);
static void note_stop(uint32_t reason);
static E25Runtime limits;
static E25Settings limit_next;
static uint32_t next_limits;
static bool limit_owner;
static void stop_timers(void);
static void pulse_start(void);
static volatile uint32_t stop_requested;

static uint32_t last_request,required_width,required_period;
static volatile uint32_t pending_plan,staged_high,staged_low,staged_id,applied_id;
static volatile EdgeEvent edge_queue[E04_EDGE_CAP];
static volatile uint32_t edge_head,edge_tail,edge_peak,edge_overflow;
static TxFrame high_store[E04_QCAP],pulse_store[E26_PULSE_CAP],wave_store[WAVE_QCAP],cap_store[E04_QCAP];
static E26Arbiter tx_arb;
static uint32_t pulse_queue_peak,control_deferred;
static TxQueue tx_high={0,0,E04_QCAP,high_store},tx_pulse={0,0,E26_PULSE_CAP,pulse_store},tx_wave={0,0,WAVE_QCAP,wave_store},tx_cap={0,0,E04_QCAP,cap_store};
typedef struct {uint8_t data[SW_MAX_WIRE];uint8_t len,kind;} TxWire;
static TxWire tx_wire[2];
static E23TxPipe tx_pipe;
static uint8_t wave_p[SW_MAX_PAYLOAD],pulse_p[SW_MAX_PAYLOAD];
static uint32_t wave_n,pulse_n,next_wave,wave_step;
static uint32_t wave_since,pulse_since;
static volatile uint32_t tx_irq_errors,tx_irq_count,tx_chain_starts,tx_idle_starts,tx_wire_bytes;
static uint32_t tx_seq,rx_seq,next_tele,next_diag,next_eng,next_e17,next_e18;
static SWParser rx_parser;
static E04Pulse pulse;
static uint32_t pulse_active,pulse_first_scan;
static uint16_t pulse_pre;
static uint32_t pulse_config, pulse_accepted;
static E16Measure eng;
static E16Window energy_window;
static uint32_t eng_id,e18_col_flags,e18_col_on,e18_col_off;
static E17Scales iv_scale;
static E17Integral iv_pulse;
static E17History residual;
static E35Next display_next;
static E17Rolling rolling;
static uint32_t e17_config,e17_accept,e17_peer,e17_flags,e17_iv_mj,e17_pred_mj,e17_previous_mean,e17_previous_n;
static uint32_t e17_history_epoch,e30_iv_bad;
static uint8_t e40_iv_status;
static void e17_context(uint32_t base){
    uint32_t id=shadow.pending?0:shadow.configured_id,accepted=timing.accepted;
    if(id!=e17_config||accepted!=e17_accept||ctl.peer!=e17_peer){
        e17_config=id;e17_accept=accepted;e17_peer=ctl.peer;
        residual=(E17History){0};display_next.present=false;
        e17_reset(&rolling,base,id&&ctl.peer?e17_window(shadow.configured[1]):0);
        ++e17_history_epoch;
        e25_epoch(&limits,limit_store.settings);
    }
}
static uint32_t e17_pulse_epoch;
typedef struct {uint32_t state,id,pulse_id,anchor,rising,offset;uint16_t sample[E05_CAP_N][3];} CaptureSlot;
static CaptureSlot cap[2]; /* one reserved pair: rising and falling */
static uint32_t cap_selected,next_cap,cap_next_tx;
void load_tx_irq(void);
typedef struct {uint32_t min[3],max[3];uint64_t sum[3],sumsq[3];} Stats;
static volatile uint16_t dma[SYNC_WORDS];
static uint16_t mirror[SYNC_MIRROR][3];
static volatile uint32_t frontier,active_adc;
static uint32_t next_uart_detail,uart_cause,uart_cause_ms,first_uart_cause,uart_stop_cause;
static uint32_t next_transport,next_timing,diag_pending,last_comm_cycles,comm_stage,last_comm_stage,max_entry_lag;
static uint32_t late_stage,late_flags,late_count,late_frontier,late_timer,late_cycles,late_entry_lag,late_comm_cycles,late_comm_stage;
static inline bool acq_ready(void){
    return active_adc&&(LL_DMA_IsActiveFlag_HT2(DMA1)||LL_DMA_IsActiveFlag_TC2(DMA1));
}
static void late_note(uint32_t stage,uint32_t ht,uint32_t tc,uint32_t elapsed,uint32_t lag){
    late_stage=stage;late_flags=(ht?1u:0u)|(tc?2u:0u);
    late_count=DMA1_Channel2->CNDTR;late_frontier=frontier;late_timer=TIM4->CNT;
    late_cycles=elapsed;late_entry_lag=lag;late_comm_cycles=last_comm_cycles;late_comm_stage=last_comm_stage;
}
static volatile uint32_t outen,finished,high_arr,low_arr,rise_stamp;
static volatile uint32_t natural_low,low_retimed,retime_id;
static uint16_t col_upper;
static bool col_ready;
static volatile uint32_t col_result,col_gate_cycle,col_gate_open,col_stop;
static volatile uint16_t col_gate_scan,col_trip_raw;
static uint32_t col_peak_blanked,col_n_blanked,pulse_col_result;
static uint16_t col_voltage(const void *ctx,uint32_t raw){return e17_voltage(ctx,raw);}
static inline void col_gate_off(void){
    ADC2->IER&=~ADC_IER_AWD1IE;ADC2->ISR=ADC_ISR_AWD1;
    TIM2->DIER&=~TIM_DIER_CC1IE;TIM2->SR=~TIM_SR_CC1IF;col_gate_open=0;
}
static inline void col_stop_now(void){
    stop_requested=1;col_stop=1;TIM2->CR1=0;finished=1;
}
static volatile EdgeStats edge;
static void lamp_low(void){LL_GPIO_ResetOutputPin(LAMP_EN_GPIO_Port,LAMP_EN_Pin);}
static void dummy_low(void){LL_GPIO_ResetOutputPin(ST_LED_GPIO_Port,ST_LED_Pin);}
static inline void watchdog_kick(void){IWDG->KR=0xaaaau;}
static void watchdog_start(void){
    /* Do not freeze the independent watchdog when the processor halts. */
    DBGMCU->APB1FZR1&=~DBGMCU_APB1FZR1_DBG_IWDG_STOP;
    IWDG->KR=0xccccu;IWDG->KR=0x5555u;
    IWDG->PR=E36_IWDG_PRESCALER;IWDG->RLR=E36_IWDG_RELOAD;
    IWDG->WINR=0xfffu;
    while(IWDG->SR){} /* if update never completes, independent reset */
    watchdog_kick();
}
static inline bool watchdog_safe(void){
    return !(TIM2->CR1&TIM_CR1_CEN)&&!(GPIOA->IDR&LAMP_EN_Pin);
}
static inline void ext(uint32_t x,volatile uint32_t *lo,volatile uint32_t *hi)
{
    if(x<*lo)*lo=x;
    if(x>*hi)*hi=x;
}
static __attribute__((optimize("O2"),noinline))
void record_edge(uint32_t rising,uint32_t tlo,uint32_t thi,uint32_t plo,
                 uint32_t phi,uint16_t count,uint32_t check)
{
    uint32_t dt=thi-tlo;
    if(dt>edge.max_write_bracket) edge.max_write_bracket=dt;
    if(rising) {
        
        rise_stamp=thi;++edge.rises;
    } else {
        ext(thi-rise_stamp,&edge.width_min,&edge.width_max);++edge.falls;
    }
    uint32_t clear=sync_phase_clear(plo,phi,check) && dt<(200u*SYNC_PERIOD+299u)/300u;
    uint32_t span=(phi+SYNC_PERIOD-plo)%SYNC_PERIOD;
    if(span>edge.phase_bracket_max)edge.phase_bracket_max=span;
    if(clear){++edge.phase_clear;++edge.phase_bins[plo/(SYNC_PERIOD/10u)];}
    else ++edge.phase_ambiguous;
    if(active_adc) {
        uint32_t f=frontier;
        uint32_t n=sync_extend(f,count);
        if(n-f>SYNC_RING+1u || (!history_ready&&n<3u)) {++edge.scan_count_bad;return;}
        uint32_t h=edge_head;
        if(h-edge_tail>=E04_EDGE_CAP){++edge_overflow;return;}
        edge_queue[h&(E04_EDGE_CAP-1u)]=(EdgeEvent){e04_edge_boundary(n,rising),rising,rising?COL_OFF:col_result,rising?UINT16_MAX:col_trip_raw};
        __DMB();edge_head=h+1u;
        if(h+1u-edge_tail>edge_peak)edge_peak=h+1u-edge_tail;

    }
}
/* AWD monitors ADC2 rank 3 only. TIM2 and ADC1_2 use identical preemption
 * priority, so edge publication has exactly one producer at a time.
 * A normal timer update wins over the blanking compare. */
static inline void col_begin(void){
    col_trip_raw=UINT16_MAX;
    if(!limit_store.settings.col_dv)return;
    col_result=COL_NO_WINDOW;
    if(!e29_window(high_arr,limit_store.settings.blank_us))return;
    col_result=COL_INVALID; /* feasible but missed runtime gate is NOT a configured bypass */
    uint32_t tick=TIM2->CNT+e29_gate_tick(limit_store.settings.blank_us);
    if(tick>=high_arr-SYNC_TIMER_4US)return;
    TIM2->CCR1=tick;TIM2->SR=~TIM_SR_CC1IF;TIM2->DIER|=TIM_DIER_CC1IE;
}
static inline void col_complete(void){
    if(!limit_store.settings.col_dv)return;
    if(col_gate_open&&col_result!=COL_TRIP){
        if(ADC2->ISR&ADC_ISR_AWD1)col_result=COL_TRIP;
        else if((uint32_t)(DWT->CYCCNT-col_gate_cycle)>=4u*SYNC_CYCLES_US)col_result=COL_CLEAR;
    }
    col_gate_off();
    if((col_result==COL_TRIP||col_result==COL_INVALID)&&(limit_store.settings.policy&4u))col_stop_now();
}
void ADC1_2_IRQHandler(void){
    if(!(ADC2->ISR&ADC_ISR_AWD1))return;
    if(!outen||!col_gate_open){ADC2->ISR=ADC_ISR_AWD1;return;}
    if(!(ADC2->IER&ADC_IER_AWD1IE))return;
    /* Where the fall update has already occurred, let TIM2 record it and
       consume the watchdog flag; do not emit an extra falling edge. */
    if(TIM2->SR&TIM_SR_UIF){ADC2->IER&=~ADC_IER_AWD1IE;return;}
    /* Snapshot DMA progress before any falling edge. Check a stable
       counter and only a completed post-gate conversion above threshold. */
    uint16_t cn=(uint16_t)TIM4->CNT;
    uint32_t rem=DMA1_Channel2->CNDTR;
    uint16_t cn2=(uint16_t)TIM4->CNT;
    bool warn=(limit_store.settings.policy&E30_COL_WARN)!=0;
    uint32_t plo=TIM3->CNT,lo=DWT->CYCCNT;
    if(!warn)lamp_low();
    uint32_t hi=DWT->CYCCNT,phi=TIM3->CNT;
    uint16_t count=(uint16_t)TIM4->CNT;
    uint32_t check=TIM3->CNT;
    col_result=COL_TRIP;
    if(cn==cn2){
        uint32_t lag=sync_dma_lag(cn,rem);
        if(e30_trip_sample(col_gate_scan,cn,lag)){
            uint16_t v=dma[3u*((cn-lag-1u)&(SYNC_RING-1u))+2u];
            if(v>col_upper)col_trip_raw=v;
        }
    }
    if(warn){ADC2->IER&=~ADC_IER_AWD1IE;ADC2->ISR=ADC_ISR_AWD1;return;}
    outen=0;natural_low=0;col_gate_off();
    if(limit_store.settings.policy&4u)col_stop_now();
    else if(stop_requested){TIM2->CR1=0;finished=1;}
    else{
        TIM2->ARR=e29_warn_arr(high_arr,low_arr);
        /* An update racing the cutoff used the old ARR. Preserve its
           remaining low interval and consume only that falling update. */
        if(TIM2->SR&TIM_SR_UIF){TIM2->ARR=low_arr;TIM2->SR=~TIM_SR_UIF;}
    }
    width_ticks_last=hi-rise_stamp;
    record_edge(0,lo,hi,plo,phi,count,check);
    if(GPIOA->IDR&LAMP_EN_Pin)++pin_bad;else ++pin_lo_seen;
}
/* Preserve E10 validated branch ordering and ARR arithmetic. PA11 now drives the physical enable. */
void sync_tim2_irq(void)
{
    uint32_t start=DWT->CYCCNT,entry=TIM2->CNT;
    uint32_t rising,lo,hi,plo,phi,check;
    uint16_t count;
    if(!(TIM2->SR&TIM_SR_UIF)){
        if((TIM2->SR&TIM_SR_CC1IF)&&(TIM2->DIER&TIM_DIER_CC1IE)){
            TIM2->DIER&=~TIM_DIER_CC1IE;TIM2->SR=~TIM_SR_CC1IF;
            if(outen){col_gate_cycle=DWT->CYCCNT;col_gate_scan=(uint16_t)TIM4->CNT;ADC2->ISR=ADC_ISR_AWD1;col_gate_open=1;ADC2->IER|=ADC_IER_AWD1IE;}
        }
        return;
    }
    LL_TIM_ClearFlag_UPDATE(TIM2);
    if(!outen&&stop_requested){TIM2->CR1=0;finished=1;return;}
    if(outen) {
        rising=0;
        col_complete();
        plo=TIM3->CNT;lo=DWT->CYCCNT;
        LL_GPIO_ResetOutputPin(LAMP_EN_GPIO_Port,LAMP_EN_Pin);
        hi=DWT->CYCCNT;phi=TIM3->CNT;count=(uint16_t)TIM4->CNT;check=TIM3->CNT;
        outen=0;LL_TIM_SetAutoReload(TIM2,low_arr);
        natural_low=1;low_retimed=0;retime_id=0;
    } else {
        rising=1;natural_low=0;
        /* Commit a complete staged tuple only before a new high interval.
         * The previous low interval has already finished. No forced UPDATE. */
        uint32_t commit=pending_plan;
        if(commit){__DMB();high_arr=staged_high;low_arr=staged_low;}
        LL_TIM_SetAutoReload(TIM2,high_arr);
        plo=TIM3->CNT;lo=DWT->CYCCNT;
        LL_GPIO_SetOutputPin(LAMP_EN_GPIO_Port,LAMP_EN_Pin);
        hi=DWT->CYCCNT;phi=TIM3->CNT;count=(uint16_t)TIM4->CNT;check=TIM3->CNT;
        outen=1;col_begin();
        if(commit){++timing.changes;applied_id=staged_id;__DMB();pending_plan=0u;}
    }
    /* Measure every actual edge against the plan which governed that interval.
     * Period across a change belongs to the PREVIOUS rising edge's plan. */
    if(rising){
        if(period_valid){
            period_ticks_last=hi-rise_stamp;ext(period_ticks_last,&edge.period_min,&edge.period_max);
            if(!low_retimed){
                uint32_t d=e08_distance(period_ticks_last,required_period);
                ++timing.period_checked;if(d>timing.max_period_error)timing.max_period_error=d;
                if(d>SYNC_PERIOD)++timing.period_bad;
            }
        }
        low_retimed=0;period_valid=1;required_period=SYNC_TIMER_DIV*(high_arr+low_arr+2u);
        required_width=SYNC_TIMER_DIV*(high_arr+1u);
    }else{
        width_ticks_last=hi-rise_stamp;
        uint32_t d=e08_distance(width_ticks_last,required_width);
        ++timing.width_checked;if(d>timing.max_width_error)timing.max_width_error=d;
        if(d>SYNC_PERIOD)++timing.width_bad;

    }
    if(TIM2->ARR!=(rising?high_arr:low_arr))++timing.arr_bad;
    record_edge(rising,lo,hi,plo,phi,count,check);
    if((GPIOA->IDR&LAMP_EN_Pin)!=0){if(rising)++pin_hi_seen;else ++pin_bad;}
    else {if(!rising)++pin_lo_seen;else ++pin_bad;}
    if(entry>edge.max_entry_cnt)edge.max_entry_cnt=entry;
    if(TIM2->SR&TIM_SR_UIF) {
        ++edge.overrun;TIM2->CR1=0;lamp_low();dummy_low();finished=1;
    } else if(!rising && stop_requested) {
        TIM2->CR1=0;finished=1;
    }
    uint32_t cycles=DWT->CYCCNT-start;
    if(cycles>edge.max_isr_cycles)edge.max_isr_cycles=cycles;
}

/* Physical USART1 PB6/PB7, USART2 untouched, test-only traffic.
 * No normal settings/supply/lamp control dispatch. */
static int uart_start(uint32_t baud)
{
    LL_APB2_GRP1_ForceReset(LL_APB2_GRP1_PERIPH_USART1);
    LL_APB2_GRP1_ReleaseReset(LL_APB2_GRP1_PERIPH_USART1);
    LL_RCC_SetUSARTClockSource(LL_RCC_USART1_CLKSOURCE_PCLK2);
    LL_USART_InitTypeDef u={0};
    u.PrescalerValue=LL_USART_PRESCALER_DIV1;u.BaudRate=baud;
    u.DataWidth=LL_USART_DATAWIDTH_8B;u.StopBits=LL_USART_STOPBITS_1;
    u.Parity=LL_USART_PARITY_NONE;u.TransferDirection=LL_USART_DIRECTION_TX_RX;
    u.HardwareFlowControl=LL_USART_HWCONTROL_NONE;u.OverSampling=LL_USART_OVERSAMPLING_16;
    if(LL_USART_Init(USART1,&u)!=SUCCESS)return 0;
    LL_USART_DisableFIFO(USART1);LL_USART_ConfigAsyncMode(USART1);
    LL_DMA_DisableChannel(DMA1,LL_DMA_CHANNEL_3);
    LL_DMA_SetPeriphRequest(DMA1,LL_DMA_CHANNEL_3,LL_DMAMUX_REQ_USART1_TX);
    LL_DMA_SetDataTransferDirection(DMA1,LL_DMA_CHANNEL_3,LL_DMA_DIRECTION_MEMORY_TO_PERIPH);
    LL_DMA_SetChannelPriorityLevel(DMA1,LL_DMA_CHANNEL_3,LL_DMA_PRIORITY_LOW);
    LL_DMA_SetMode(DMA1,LL_DMA_CHANNEL_3,LL_DMA_MODE_NORMAL);
    LL_DMA_SetPeriphIncMode(DMA1,LL_DMA_CHANNEL_3,LL_DMA_PERIPH_NOINCREMENT);
    LL_DMA_SetMemoryIncMode(DMA1,LL_DMA_CHANNEL_3,LL_DMA_MEMORY_INCREMENT);
    LL_DMA_SetPeriphSize(DMA1,LL_DMA_CHANNEL_3,LL_DMA_PDATAALIGN_BYTE);
    LL_DMA_SetMemorySize(DMA1,LL_DMA_CHANNEL_3,LL_DMA_MDATAALIGN_BYTE);
    LL_DMA_ClearFlag_GI3(DMA1);
    LL_DMA_EnableIT_TC(DMA1,LL_DMA_CHANNEL_3);
    LL_DMA_EnableIT_TE(DMA1,LL_DMA_CHANNEL_3);
    NVIC_ClearPendingIRQ(DMA1_Channel3_IRQn);
    NVIC_EnableIRQ(DMA1_Channel3_IRQn);
    LL_USART_EnableDMAReq_TX(USART1);LL_USART_Enable(USART1);
    uint32_t t=DWT->CYCCNT;
    while(!LL_USART_IsActiveFlag_TEACK(USART1)||!LL_USART_IsActiveFlag_REACK(USART1))
        if((uint32_t)(DWT->CYCCNT-t)>S_TIMEOUT_TICKS)return 0;
    link_rx_start();LL_GPIO_SetPinMode(GPIOB,LL_GPIO_PIN_6,LL_GPIO_MODE_ALTERNATE);
    return 1;
}
void load_rx_irq(void){link_rx_handle_irq();}
/* IRQ and foreground call with TX DMA completion serialized. Hardware
 * DMA TC releases the memory slot, not the last bit on the wire. No GPIO
 * direction change: the USART can shift the trailing bytes while DMA
 * feeds the next ordered COBS frame. */
static inline void tx_launch(void){
    if(!e23_tx_start(&tx_pipe))return;
    const TxWire *w=&tx_wire[e23_tx_slot(tx_pipe.tail)];
    __DMB();
    LL_DMA_ConfigAddresses(DMA1,LL_DMA_CHANNEL_3,(uint32_t)w->data,
        (uint32_t)&USART1->TDR,LL_DMA_DIRECTION_MEMORY_TO_PERIPH);
    LL_DMA_SetDataLength(DMA1,LL_DMA_CHANNEL_3,w->len);
    LL_DMA_EnableChannel(DMA1,LL_DMA_CHANNEL_3);
}
void load_tx_irq(void)
{
    uint32_t te=LL_DMA_IsActiveFlag_TE3(DMA1),tc=LL_DMA_IsActiveFlag_TC3(DMA1);
    LL_DMA_ClearFlag_GI3(DMA1);
    if(te){++tx_irq_errors;LL_DMA_DisableChannel(DMA1,LL_DMA_CHANNEL_3);return;}
    if(tc){
        LL_DMA_DisableChannel(DMA1,LL_DMA_CHANNEL_3);
        if(!tx_pipe.busy){++tx_irq_errors;return;}
        const TxWire *w=&tx_wire[e23_tx_slot(tx_pipe.tail)];
        ++tx_irq_count;++work.sent[w->kind];tx_wire_bytes+=w->len;
        (void)e23_tx_complete(&tx_pipe);
        if(tx_pipe.head!=tx_pipe.tail){++tx_chain_starts;tx_launch();}
    }
}
static void uart_stop(void)
{
    link_rx_stop();NVIC_DisableIRQ(DMA1_Channel3_IRQn);
    LL_DMA_DisableChannel(DMA1,LL_DMA_CHANNEL_3);
    LL_DMA_ClearFlag_GI3(DMA1);
    LL_USART_DisableDMAReq_TX(USART1);LL_USART_Disable(USART1);
    NVIC_ClearPendingIRQ(DMA1_Channel3_IRQn);
}
static __attribute__((optimize("O2"))) void tx_service(void)
{
    if(tx_irq_errors||!e23_tx_room(&tx_pipe))return;
    /* Existing priority and capture pacing are retained. Only one frame
       is encoded per call; one additional wire slot can be staged. */
    uint32_t now=DWT->CYCCNT;
    unsigned lane=e26_pick(&tx_arb,tx_high.head!=tx_high.tail,tx_pulse.head!=tx_pulse.tail,
        tx_wave.head!=tx_wave.tail,tx_cap.head!=tx_cap.tail&&(int32_t)(now-cap_next_tx)>=0);
    if(lane==E26_EMPTY)return;
    TxQueue *q=lane==E26_CONTROL?&tx_high:lane==E26_PULSE?&tx_pulse:lane==E26_CAPTURE?&tx_cap:&tx_wave;
    TxFrame *f=&q->q[q->tail&(q->capacity-1u)];
    TxWire *w=&tx_wire[e23_tx_slot(tx_pipe.head)];
    w->kind=f->kind;
    w->len=sw_encode(f->type,(uint16_t)tx_seq++,last_ms,E10_MAIN_BOOT,f->data,w->data);
    if(!w->len){++tx_irq_errors;return;}
    work.link_hash=link_hash(work.link_hash,f->type,f->data);
    if(q==&tx_cap)cap_next_tx=now+3u*SYNC_CLOCK/200u;
    ++q->tail;
    /* No IRQ can consume the slot until all bytes/metadata are published.
       If DMA finished during encoding, launch from idle here. */
    /* Serialize only the DMA TX IRQ; do not delay the highest-priority
       pulse timer while programming the DMA peripheral. */
    NVIC_DisableIRQ(DMA1_Channel3_IRQn);
    __DMB();e23_tx_publish(&tx_pipe);
    if(!tx_pipe.busy&&!tx_irq_errors){++tx_idle_starts;tx_launch();}
    NVIC_EnableIRQ(DMA1_Channel3_IRQn);
}
static bool e16_pulse_payload_valid(const uint8_t *p){
    unsigned n=p[0];
    if(!n||n>E05_PULSE_N||!e05_zero(p+1,3))return false;
    for(unsigned i=0;i<n;++i){
        const uint8_t *q=p+4u+i*E05_PULSE_BYTES;
        if(!sw_get32(q)||(sw_get16(q+26)&~1023u))return false;
        for(unsigned j=12u;j<20u;j+=2u)if(sw_get16(q+j)>4095u)return false;
        if(sw_get16(q+20)>10000u||sw_get16(q+22)>10000u)return false;
    }
    return e05_zero(p+4u+n*E05_PULSE_BYTES,(E05_PULSE_N-n)*E05_PULSE_BYTES);
}
static __attribute__((optimize("O2"),noinline)) void offer(uint32_t kind,uint8_t type,const uint8_t *p,uint32_t n,uint32_t now)
{
    ++work.offered[kind];
    TxQueue *q=kind==2u?&tx_wave:kind==3u?&tx_cap:kind==1u?&tx_pulse:&tx_high;
    uint32_t used=q->head-q->tail;
    if(used>=q->capacity) {
        ++work.dropped[kind];if(kind==2u)work.wave_samples_drop+=n;
        return;
    }
    TxFrame *f=&q->q[q->head&(q->capacity-1u)];
    (void)now;
    f->kind=(uint8_t)kind;f->n=(uint8_t)n;f->type=type;
    if(kind&&!(type==SW_PULSE?e16_pulse_payload_valid(p):e05_payload_valid(type,p))){++work.packet_bad;return;}
    memcpy(f->data,p,sw_len(type));
    ++q->head;++work.queued[kind];
    if(kind==2u){if(used+1u>work.wave_peak)work.wave_peak=used+1u;}
    else if(kind==3u){if(used+1u>work.cap_peak)work.cap_peak=used+1u;}
    else if(kind==1u){if(used+1u>pulse_queue_peak)pulse_queue_peak=used+1u;}
    else if(used+1u>work.high_peak)work.high_peak=used+1u;
}
static __attribute__((optimize("O2"))) void wave_flush(uint32_t now)
{
    if(!wave_n)return;
    wave_p[6]=(uint8_t)wave_n;
    offer(2u,SW_WAVE,wave_p,wave_n,now);wave_n=0;
}
static __attribute__((optimize("O2"))) void pulse_flush(uint32_t now)
{
    if(!pulse_n)return;
    pulse_p[0]=(uint8_t)pulse_n;
    offer(1u,SW_PULSE,pulse_p,pulse_n,now);pulse_n=0;
}
static __attribute__((optimize("O2"))) void wave_add(uint32_t seq,const uint16_t *v)
{
    if(!wave_n){
        memset(wave_p,0,sizeof wave_p);wave_since=DWT->CYCCNT;
        sw_put32(wave_p,seq);sw_put16(wave_p+4,(uint16_t)wave_step);
    }
    e05_scan_put(wave_p+8u+6u*wave_n,v);
    ++wave_n;++work.wave_samples;
    if(wave_n==E05_WAVE_N)wave_flush(DWT->CYCCNT);
}
/* Limit decisions are made on the existing delayed measurement path.
 * An inhibit prevents new rising edges; a high interval already in progress
 * ends naturally. This is not a hardware over-current/collector cutoff. */
static inline void limit_react(void){
    if(e25_trip(&limits,limit_store.settings)&&(ctl.state==E10_RUNNING||ctl.state==E10_ARMED)){
        note_stop(D_LIMIT);inhibit(E10_INHIBITED);
    }
}
static inline void limit_power(void){
    E25Settings x=limit_store.settings;
    if(!x.power_dw||!limits.new_pulse||!rolling.ready)return;
    bool ok=e17_config&&e17_config==shadow.configured_id&&!shadow.pending&&
        nv.generation&&shadow.configured[3]==nv.cap;
    bool cap_ok=ok&&(nv.mask&1u)&&e32_power_protection_valid(&rolling);
    bool lamp_ok=ok&&iv_scale.valid&&!rolling.lamp_bad&&!rolling.overflow;
    e25_power(&limits,x,true,(E23Value){cap_ok?e17_power(&rolling):0,cap_ok},
                              (E23Value){lamp_ok?e18_lamp_power(&rolling):0,lamp_ok});
    limit_react();
}
static inline void limit_next_energy(void){
    E25Settings x=limit_store.settings;
    if(!x.energy_mj||!residual.n||outen||pulse_active||edge_tail!=edge_head||!history_ready||
       ctl.state!=E10_RUNNING||shadow.pending||e17_config!=shadow.configured_id)return;
    /* Latest copied bus sample, not an instantaneous sample at the rising
       edge. Prediction is advisory between pulses, with no first-pulse claim. */
    uint16_t bus=e17_voltage(&iv_scale.voltage[0],mirror[(frontier-1u)&(SYNC_MIRROR-1u)][0]);
    uint32_t next=0;
    bool valid=bus!=E17_INVALID&&e17_predict(&residual,nv.cap,bus,&next);
    e25_prediction(&limits,x,(E23Value){next,valid});
    limit_react();
}
static __attribute__((optimize("O2"))) void pulse_finish(uint32_t boundary)
{
    ++work.pulses_measured;
    uint32_t n=pulse.n;
    if(!n)++work.pulses_empty;
    if(n<work.pulse_samples_min)work.pulse_samples_min=n;
    if(n>work.pulse_samples_max)work.pulse_samples_max=n;
    work.pulse_samples_total+=n;
    work.last_pulse_samples=n;work.last_ipeak=pulse.ipeak;
    work.last_bus_first=pulse.bus_first;work.last_bus_last=pulse.bus_last;
    work.last_bus_min=n?pulse.bus_min:0;work.last_col_peak=pulse.col_peak;
    pulse_ms=last_ms;
    bool cap_ok=nv.generation&&pulse_config&&pulse_config==shadow.configured_id&&pulse_accepted==timing.accepted&&
        !shadow.pending&&shadow.configured[3]==nv.cap;
    uint32_t tail_count=frontier-boundary;
    if(tail_count>SYNC_MIRROR)tail_count=0;
    if(tail_count>E41_TAIL_SCANS)tail_count=E41_TAIL_SCANS;
    if(edge_head-edge_tail>1u){
        EdgeEvent next=edge_queue[(edge_tail+1u)&(E04_EDGE_CAP-1u)];
        if(next.rising&&e10_before(next.boundary-2u,boundary+tail_count))
            tail_count=e10_after(next.boundary-2u,boundary)?next.boundary-2u-boundary:0u;
    }
    E41Tail tail=e41_tail(&iv_pulse,&iv_scale,mirror,SYNC_MIRROR-1u,boundary,tail_count,(uint16_t)pulse.ipeak);
    work.last_ipeak=tail.peak;
    /* A missing residual is not a zero-energy measurement. Keep collector
     * peak and guarded sample counts unchanged. */
    eng=e16_measure(&nv,pulse_pre,tail.post,tail.peak,(uint16_t)pulse.col_peak,n,cap_ok);
    if(!tail.post_ok)eng.flags&=~(E16_POST|E16_POST_EST|E16_ENERGY|E16_RISING_V);
    if(!tail.tail_ok)eng.flags&=~(E16_I|E16_I_GAIN);
    eng_id=work.pulses_measured;
    e17_flags=(n<25u?E17_SHORT:0u)|(iv_scale.nominal?E17_NOMINAL:0u)|(iv_pulse.neg?E17_NEG:0u);
    e17_iv_mj=e17_pred_mj=0;e30_iv_bad=iv_pulse.bad;
    e40_iv_status=(uint8_t)e40_iv_reason(&iv_pulse,n+tail.n,e17_pulse_epoch==e17_history_epoch);
    e17_previous_n=residual.n;e17_previous_mean=e17_mean(&residual);
    if(tail.tail_ok&&n+tail.n==iv_pulse.n&&e17_pulse_epoch==e17_history_epoch&&e17_integral_mj(&iv_pulse,&e17_iv_mj))e17_flags|=E17_IV;
    if((eng.flags&(E16_PRE|E16_PRE_EST|E16_CAP))==(E16_PRE|E16_CAP)&&
       e17_pulse_epoch==e17_history_epoch&&e17_predict(&residual,nv.cap,eng.pre_dv,&e17_pred_mj))e17_flags|=E17_PRED;
    if(e32_energy_protection_valid(&eng)&&e17_pulse_epoch==e17_history_epoch)e17_residual(&residual,eng.post_dv);
    else {residual=(E17History){0};display_next.present=false;}
    e17_push(&rolling,boundary,&eng,(e17_flags&E17_IV)!=0,e17_iv_mj);
    if(limit_store.settings.energy_mj||limit_store.settings.power_dw){
        bool same=cap_ok&&e17_pulse_epoch==e17_history_epoch;
        e25_pulse(&limits,limit_store.settings,
            (E23Value){eng.energy_mj,same&&e32_energy_protection_valid(&eng)},
            (E23Value){e17_iv_mj,same&&(e17_flags&E17_IV)!=0});
        limit_react();limit_power();
    }
    /* Displayed maximum after blanking and acquisition guard. The actual
     * fast cutoff uses ADC2 watchdog, not this delayed block calculation.
     * Off is sampled maximum over the next 100 us; independent of BUS POST. */
    e18_col_flags=e18_col_on=e18_col_off=0;
    if(nv.mask&4u){
        uint16_t on=(limit_store.settings.blank_us||limit_store.settings.col_dv)?
            (col_n_blanked?e17_voltage(&iv_scale.voltage[1],col_peak_blanked):E17_INVALID):
            (n?e17_voltage(&iv_scale.voltage[1],pulse.col_peak):E17_INVALID);
        uint32_t start=boundary+2u,n_off=E30_OFF_SCANS;
        if(edge_head-edge_tail>1u){
            EdgeEvent next=edge_queue[(edge_tail+1u)&(E04_EDGE_CAP-1u)];
            /* Rising boundary +1 guard: last wholly off scan < boundary-2. */
            if(next.rising&&e10_before(next.boundary-2u,start+n_off))
                n_off=e10_after(next.boundary-2u,start)?next.boundary-2u-start:0u;
        }
        uint16_t off=e17_voltage(&iv_scale.voltage[1],e30_off_peak((const uint16_t (*)[3])mirror,SYNC_MIRROR-1u,start,n_off));
        if(n_off!=E30_OFF_SCANS)off=E17_INVALID;
        if(on!=E17_INVALID&&pulse_col_result!=COL_NO_WINDOW&&pulse_col_result!=COL_INVALID){e18_col_flags|=2u;e18_col_on=on;}
        if(off!=E17_INVALID){e18_col_flags|=4u;e18_col_off=off;}
        /* E33 op28 flags bit 3 + upper half contain paired VCE estimate;
         * existing raw collector ON/OFF words retain their meanings.
         * A truncated watchdog trip may lack the exact paired trip scan. */
        if(iv_pulse.vce_seen&&!iv_pulse.vce_bad&&pulse_col_result!=COL_NO_WINDOW&&pulse_col_result!=COL_INVALID&&
           (pulse_col_result!=COL_TRIP||(limit_store.settings.policy&E30_COL_WARN)))
            e18_col_flags|=8u|((uint32_t)iv_pulse.vce_peak<<16);
    }
    e16_add_pulse(&energy_window,boundary,&eng);
    if(!work.pulse_stream)return;
    if(!pulse_n){memset(pulse_p,0,sizeof pulse_p);pulse_since=DWT->CYCCNT;}
    uint8_t *p=pulse_p+4u+E05_PULSE_BYTES*pulse_n;
    sw_put32(p,eng_id);sw_put32(p+4,pulse_first_scan);sw_put32(p+8,n);
    const uint16_t words[]={eng.raw_i,eng.raw_pre,eng.raw_post,eng.raw_col,eng.pre_dv,eng.post_dv,eng.i_da,eng.flags};
    for(unsigned k=0;k<8u;++k)sw_put16(p+12u+2u*k,words[k]);
    sw_put32(p+28,eng.energy_mj);
    ++pulse_n;++work.pulse_records;
    if(pulse_n==E05_PULSE_N)pulse_flush(DWT->CYCCNT);
}
/* Admission reserves both slots for a selected pulse. No blocking to
 * wait for UART resources. The one-half lag means complete edge windows
 * are already in mirror, including the post-trigger samples. */
static __attribute__((optimize("O2"))) void capture_add(unsigned slot,uint32_t anchor,uint32_t rising)
{
    CaptureSlot *s=&cap[slot];
    uint32_t start=anchor-E05_CAP_PRE,d=frontier-start;
    if(d<E05_CAP_N||d>SYNC_MIRROR){++work.capture_bad;s->state=0;return;}
    for(unsigned k=0;k<E05_CAP_N;++k)for(unsigned c=0;c<3u;++c)s->sample[k][c]=mirror[(start+k)&(SYNC_MIRROR-1u)][c];
    s->id=2u*work.capture_pairs-(rising?1u:0u);
    s->pulse_id=work.pulses_measured+1u;s->anchor=anchor;s->rising=rising;
    s->offset=0;s->state=2u;
    ++work.capture_edges;work.capture_samples+=E05_CAP_N;

}
static __attribute__((optimize("O2"))) void capture_on_edge(EdgeEvent e)
{
    if(!work.capture_hz)return;
    uint32_t anchor=e.rising?e.boundary-1u:e.boundary+2u;
    if(e.rising){
        if(next_cap&&e10_before(anchor,next_cap))return;
        next_cap=anchor+SYNC_RATE/work.capture_hz;
        ++work.capture_requested;
        if(cap[0].state||cap[1].state){++work.capture_skipped;return;}
        if(tx_cap.head==tx_cap.tail)cap_next_tx=DWT->CYCCNT;
        ++work.capture_pairs;cap_selected=1u;cap[1].state=1u;
        capture_add(0u,anchor,1u);
    }else if(cap_selected){
        capture_add(1u,anchor,0u);cap_selected=0;
    }
}
static __attribute__((optimize("O2"))) void capture_service(void)
{
    if(tx_cap.head-tx_cap.tail>=E04_QCAP)return;
    for(unsigned k=0;k<2u;++k){
        CaptureSlot *s=&cap[k];
        if(s->state!=2u)continue;
        uint8_t p[SW_MAX_PAYLOAD];
        unsigned n=e05_capture_pack(p,s->id,s->pulse_id,s->anchor,s->rising,s->offset,s->sample);
        if(!n){++work.capture_bad;s->state=0;return;}
        offer(3u,SW_CAPTURE,p,n,DWT->CYCCNT);
        ++work.capture_chunks;s->offset+=n;
        if(s->offset==E05_CAP_N)s->state=0;
        return; /* bounded work per call */
    }
}
static inline void e35_capture_off(uint32_t scan){
    if(ctl.state!=E10_RUNNING||!residual.n)return;
    e35_next_capture(&display_next,&residual,e17_history_epoch,scan,mirror[scan&(SYNC_MIRROR-1u)][0]);
}
/* Classify one already copied half, deliberately one half behind frontier,
 * so edge metadata is published before any candidate scan is consumed. */
static __attribute__((optimize("O2"),noinline)) void work_block(uint32_t base)
{
    const uint32_t end=base+SYNC_HALF;
    e17_context(base);
    /* Both the delayed half and its mirror rows are contiguous. New ISR
     * events published while consuming it cannot refer to this old half. */
    _Static_assert(SYNC_HALF<=E04_SPAN_MAX,"span bound");
    _Static_assert(SYNC_MIRROR%SYNC_HALF==0u,"aligned mirror halves");
    for(uint32_t i=base;i!=end;) {
        uint32_t stop=end;
        while(edge_tail!=edge_head) {
            __DMB();
            EdgeEvent e=edge_queue[edge_tail&(E04_EDGE_CAP-1u)];
            if(e10_after(e.boundary,i)){
                if(e10_before(e.boundary,stop))stop=e.boundary;
                break;
            }
            if(e10_before(e.boundary,i))++work.edge_order_bad;
            capture_on_edge(e);
            if(e.rising) {
                if(pulse_active)++work.edge_order_bad;
                pulse_first_scan=e.boundary;
                pulse_pre=mirror[(e.boundary-3u)&(SYNC_MIRROR-1u)][0];
                pulse_config=shadow.pending?0:shadow.configured_id;pulse_accepted=timing.accepted;
                iv_pulse=(E17Integral){0};e17_pulse_epoch=e17_history_epoch;
                pulse=(E04Pulse){.bus_min=4095u};pulse_active=1;col_peak_blanked=col_n_blanked=0;
            } else {
                if(!pulse_active)++work.edge_order_bad;
                else{
                    pulse_col_result=e.col;
                    if(e.trip_raw!=UINT16_MAX){
                        if(e.trip_raw>col_peak_blanked)col_peak_blanked=e.trip_raw;
                        ++col_n_blanked;
                    }
                    e29_observation(&limits,limit_store.settings,e.col);
                    pulse_finish(e.boundary);
                }
                pulse_active=0;
            }
            ++edge_tail;
        }
        if(pulse_active){
            uint32_t vce_skip=0;
            if(limit_store.settings.blank_us||limit_store.settings.col_dv){
                uint32_t skip=(limit_store.settings.blank_us+1u)/2u+2u;
                uint32_t start=i;
                if(i-pulse_first_scan<skip){uint32_t d=skip-(i-pulse_first_scan);start+=d<stop-i?d:stop-i;}
                vce_skip=start-i;
                for(uint32_t k=start;k!=stop;++k){
                    uint32_t raw=mirror[k&(SYNC_MIRROR-1u)][2];
                    if(raw>col_peak_blanked)col_peak_blanked=raw;
                    ++col_n_blanked;
                }
            }
            e33_integrate(&iv_pulse,&iv_scale,&mirror[i&(SYNC_MIRROR-1u)],stop-i,vce_skip);
            e04_accum_span(&pulse,&mirror[i&(SYNC_MIRROR-1u)],stop-i,
                           &work.sum_current,&work.sum_raw_product);
        }else{
            uint32_t scan;
            if(e35_off_sample(i,stop,&scan))
                e35_capture_off(scan);
        }
        /* Match E04 ordering: waveform records before the next edge,
         * with the edge itself handled before its boundary sample. */
        if(wave_step){
            if(e10_before(next_wave,i)){++work.edge_order_bad;return;}
            while(e10_before(next_wave,stop)){
                if(ctl.peer)wave_add(next_wave,mirror[next_wave&(SYNC_MIRROR-1u)]);
                next_wave+=wave_step;
            }
        }
        i=stop;
    }
    e16_advance(&energy_window,end);
    uint32_t old_n=rolling.n,old_ready=rolling.ready;
    e17_roll(&rolling,end);
    if(old_n!=rolling.n||old_ready!=rolling.ready)limit_power();
    limit_next_energy();
}
/* Reschedule only a natural, already-low interval. A pending timer IRQ
 * retains precedence. Explicit inhibit/collector cutoff/fault states are
 * never eligible. New parameters still commit at the next actual rising
 * edge. A changed transition period is measured but excluded from the
 * steady-state timing-error accumulator. */
static void retime_service(void){
    if(!pending_plan||!natural_low||outen||stop_requested||fault||
       ctl.state!=E10_RUNNING||retime_id==staged_id)return;
    uint32_t mask=__get_PRIMASK();__disable_irq();
    if(pending_plan&&natural_low&&!outen&&!stop_requested&&!fault&&
       ctl.state==E10_RUNNING&&retime_id!=staged_id&&
       (TIM2->CR1&TIM_CR1_CEN)&&!(GPIOA->IDR&LAMP_EN_Pin)){
        uint32_t old_period=high_arr+low_arr;
        uint32_t next_period=staged_high+staged_low;
        if(old_period!=next_period||low_retimed){
            TIM2->CR1&=~TIM_CR1_CEN;
            /* If UPDATE won the race, leave ARR/flag intact for the ISR. */
            if(!(TIM2->SR&TIM_SR_UIF)){
                uint32_t arr=e43_low_arr(high_arr,staged_high,staged_low,TIM2->CNT);
                if(arr!=TIM2->ARR){TIM2->ARR=arr;low_retimed=1;}
                retime_id=staged_id;
            }
            TIM2->CR1|=TIM_CR1_CEN;
        }else retime_id=staged_id;
    }
    __set_PRIMASK(mask);
}
/* Publish configured ACK only once the timer ISR has activated the staged
 * plan, or after confirming a metadata-only transaction leaves it unchanged. */
static __attribute__((optimize("O2"))) void apply_service(void){
    retime_service();
    if(!shadow.pending || pending_plan || applied_id!=shadow.pending)return;
    E07Tuple t={shadow.original[0],shadow.original[1],shadow.original[2],shadow.original[3]};
    uint32_t tuple[4]={e07_limited(t),t.f,t.v,t.c};
    SyncPlan p;
    if(!sync_plan(t.f,tuple[0],&p)||high_arr!=p.high||low_arr!=p.low){++timing.stage_bad;return;}
    timing.last_id=shadow.pending;++timing.commits;
    sw_request_configured(&shadow,tuple);
}
/* Request parsing + plan calculation are outside the critical section.
 * Only a complete plan is published, at a rising boundary. */
static __attribute__((optimize("Os"))) void settings_receive(SWFrame *f){
    ++timing.requests;
    if(!ctl.peer||fault||save_pending)return;
    for(unsigned retry=0;retry<3u;++retry){
        apply_service();
        SWRequest next=shadow;
        uint8_t action=sw_request(&next,E10_MAIN_BOOT,f);
        if(action==SR_DROP){++work.rx_errors;return;}
        if(action==SR_REJECT){e15_revoke(&arm);++timing.rejected;shadow=next;return;}
        last_request=DWT->CYCCNT;
        if(action==SR_HEARTBEAT){++timing.heartbeats;shadow=next;return;}
        e15_revoke(&arm);E07Tuple t={next.original[0],next.original[1],next.original[2],next.original[3]};
        SyncPlan p;
        if(!sync_plan(t.f,e07_limited(t),&p)){++timing.stage_bad;return;}
        uint32_t mask=__get_PRIMASK();__disable_irq();
        if(shadow.pending&&!pending_plan&&applied_id==shadow.pending){
            __set_PRIMASK(mask);continue;
        }
        if(pending_plan)++timing.superseded;
        shadow=next;++timing.accepted;
        if(ctl.state==E10_INHIBITED||ctl.state==E10_WAIT){
            high_arr=p.high;low_arr=p.low;pending_plan=0;applied_id=staged_id=shadow.pending;
        }else if(applied_id&&high_arr==p.high&&low_arr==p.low&&!low_retimed){
            pending_plan=0;applied_id=staged_id=shadow.pending;
        }else{
            staged_high=p.high;staged_low=p.low;staged_id=shadow.pending;
            __DMB();pending_plan=1;
        }
        __set_PRIMASK(mask);apply_service();return;
    }
    ++timing.stage_bad;
}
/* No new rising edge after inhibit; high interval ends at its natural falling edge. */
static void note_stop(uint32_t reason){
    if(ctl.state==E10_RUNNING||ctl.state==E10_ARMED){disarm_reason=reason;disarm_ms=last_ms;disarm_pulses=work.pulses_measured;}
}
static void inhibit(uint32_t target){
    e15_revoke(&arm);stop_target=target;uint32_t mask=__get_PRIMASK();__disable_irq();
    stop_requested=1;
    if(!outen){TIM2->CR1=0;finished=1;}
    ctl.state=E10_STOPPING;
    __set_PRIMASK(mask);
}
static void lose_peer(uint32_t reason){
    ++diag_rx[D_LOSS];limit_owner=false;note_stop(reason);rx_recovery=(E20Recovery){0};
    if(!fault)inhibit(E10_WAIT);
    e15_exit(&arm);ctl.peer=0;ctl.last_cmd=ctl.cmd_result=ctl.cmd_op=0;
    shadow=(SWRequest)SW_REQUEST_INITIAL;pending_plan=applied_id=0;
    cal_pending=cal_wait=0;clear_preview();wave_n=0;eng=(E16Measure){0};eng_id=0;e17_flags=e17_previous_mean=e17_previous_n=0;
    ++rx_total_errors;
}
static __attribute__((optimize("Os"))) void reply_cal(uint32_t id,uint32_t mask,uint32_t ref,uint32_t status){
    e10_packet(cal_result,E10_CAL_RESULT,ctl.peer,id);sw_put32(cal_result+16,status);
    sw_put32(cal_result+20,mask);sw_put32(cal_result+24,ref);
    if(status==E10_OK){
        if(mask==2u){
            preview_mask&=~2u;
            if(!ref){
                zero_mask&=~2u;izero=ihigh=iref=0;
                if(e11_capture_valid(raw_mean[1],raw_minmax[1],0)){
                    izero=raw_mean[1];zero_mask|=2u;preview_mask|=2u;
                }
            }else if((zero_mask&2u)&&e11_capture_valid(raw_mean[1],raw_minmax[1],ref)&&
                       e15_current_gain_valid(izero,raw_mean[1],ref)){
                ihigh=raw_mean[1];iref=ref;preview_mask|=2u;
            }
        }
        for(unsigned i=0;i<2;++i){
            uint32_t bit=1u<<(2*i),c=2*i;
            if(!(mask&bit))continue;
            preview_mask&=~bit;
            if(!ref){zero_mask&=~bit;memset(&candidate[i],0,sizeof candidate[i]);}
            if(!e11_capture_valid(raw_mean[c],raw_minmax[c],ref))continue;
            if(!ref){if(e13_add(&candidate[i],raw_mean[c],0))zero_mask|=bit;}
            else if((zero_mask&bit)&&e13_add(&candidate[i],raw_mean[c],ref))preview_mask|=bit;
        }
        preview_id=id;
        sw_put32(cal_result+52,zero_mask);sw_put32(cal_result+56,preview_mask);sw_put32(cal_result+60,preview_id);
        sw_put32(cal_result+28,raw_serial);sw_put32(cal_result+32,last_raw_n);
        sw_put32(cal_result+36,raw_mean[mask==2u?1u:0u]);sw_put32(cal_result+40,raw_mean[2]);
        sw_put32(cal_result+44,raw_minmax[mask==2u?1u:0u]);sw_put32(cal_result+48,raw_minmax[2]);
    }
    cal_pending=1;
}
static uint32_t arm_blockers(void){
    return ((!history_ready||!raw_valid)?1u:0u)|(cal_wait||arm.calibration?2u:0u)|
        (!e25_can_arm(limit_store.settings,limit_store.valid,iv_scale.valid)?4u:0u)|
        (!(limit_owner||!e25_enabled(limit_store.settings))?8u:0u)|
        (shadow.configured[3]!=nv.cap?16u:0u)|
        (!shadow.configured_id||shadow.pending?32u:0u)|
        (limit_store.settings.col_dv&&!(col_ready&&iv_scale.valid)?64u:0u);
}
static __attribute__((optimize("Os"))) void control_receive(const SWFrame *f){
    const uint8_t *p=f->p;
    uint32_t op=sw_get32(p+4),peer=sw_get32(p+8),id=sw_get32(p+12),arg=sw_get32(p+16);
    if(!peer||peer!=f->boot||!id||save_pending)return;
    if(op==E10_HELLO){
        if(arg!=E39_CONTRACT||!e05_zero(p+20,44)){
            /* Unknown/legacy HELLO cannot establish ownership or prolong it. */
            if(ctl.peer)lose_peer(D_HELLO);
            return;
        }
        if(fault)return;
        /* A HELLO, even from a reboot with the same token, cannot arm. */
        limit_owner=false;note_stop(D_HELLO);e15_exit(&arm);inhibit(E10_INHIBITED);e10_hello(&ctl,peer,id);ctl.state=E10_STOPPING;
        shadow=(SWRequest)SW_REQUEST_INITIAL;pending_plan=applied_id=0;
        rx_recovery=(E20Recovery){0};rx_uptime=f->uptime;rx_seq=(uint16_t)(f->seq+1u);last_request=DWT->CYCCNT;++link_epoch;
        cal_pending=cal_wait=0;clear_preview();wave_n=0;eng=(E16Measure){0};eng_id=0;e17_flags=e17_previous_mean=e17_previous_n=0;return;
    }
    if(peer!=ctl.peer||fault)return;
    if(id==ctl.last_cmd){
        if(op==E10_CAL_CAPTURE&&ctl.cmd_op==E10_CAL_CAPTURE&&sw_get32(cal_result+12)==id&&sw_get32(cal_result+8)==peer)cal_pending=1;
        return; /* duplicate commands are idempotent */
    }
    if(!e10_after(id,ctl.last_cmd))return;
    uint32_t status=E10_DENIED;
    bool ready=(!limit_store.settings.col_dv||(col_ready&&iv_scale.valid))&&history_ready&&raw_valid&&!cal_wait&&e25_can_arm(limit_store.settings,limit_store.valid,iv_scale.valid)&&(limit_owner||!e25_enabled(limit_store.settings))&&shadow.configured[3]==nv.cap&&e10_arm_allowed(&ctl,peer,id,arg,shadow.configured_id,shadow.pending);
    if(op==E15_ARM_PREP){
        if(e05_zero(p+20,44)&&e15_prepare(&arm,peer,arg,id,last_ms,ready))status=E10_OK;
        else e15_revoke(&arm);
    }else if(op==E10_ARM){
        uint32_t token=sw_get32(p+20);
        if(e15_confirm(&arm,peer,arg,token,last_ms,ready&&e05_zero(p+24,40)&&ctl.last_cmd==token&&ctl.cmd_op==E15_ARM_PREP)){
            ctl.state=E10_ARMED;clear_preview();status=E10_OK;
        }
    }
#ifdef DEBUG
    else if(op==44u){
        /* Dedicated isolated-bench test, not a reset/arm bypass. No ACK
         * from Main: the independent reset is the evidence. */
        if(arg==0x57444737u&&e05_zero(p+20,44)&&ctl.state==E10_INHIBITED&&
           !arm.calibration&&!arm.token&&!cal_wait&&!shadow.pending&&
           !outen&&watchdog_safe()){
            e15_revoke(&arm);
            __disable_irq();
            /* No foreground or interrupt can issue an edge or refresh. */
            for(;;){__NOP();}
        }
    }
#endif
    else if(op==E10_DISARM){
        e15_revoke(&arm);
        if(e05_zero(p+16,48)){note_stop(D_COMMAND);inhibit(E10_INHIBITED);status=E10_OK;}
    }else if(op==E15_CAL_ENTER||op==E15_CAL_EXIT){
        e15_revoke(&arm);
        if(e05_zero(p+16,48)){
            note_stop(D_CAL);if(op==E15_CAL_ENTER)e15_enter(&arm);else e15_exit(&arm);
            inhibit(E10_INHIBITED);cal_wait=cal_pending=0;clear_preview();status=E10_OK;
        }
    }else if(op==E10_CAL_CAPTURE){
        e15_revoke(&arm);
        uint32_t mv=sw_get32(p+20);
        status=!e05_zero(p+24,40)||!e10_ref_valid(arg,mv)?E10_INVALID:
            (!arm.calibration||ctl.state!=E10_INHIBITED)?E10_DENIED:cal_wait?E10_BUSY:E10_OK;
        if(status==E10_OK){
            /* Two window boundaries guarantee all samples are acquired after
               receipt; reference voltage is metadata, never applied by us. */
            cal_wait=1;cal_id=id;cal_mask=arg;cal_ref=mv;cal_serial=raw_serial+2u;
            memset(cal_result,0,sizeof cal_result);
        }else reply_cal(id,arg,mv,status);
    }else if(op==E25_SYNC){
        E25Settings x=e25_unpack(arg,sw_get32(p+20));x.col_dv=sw_get32(p+24);x.blank_us=sw_get32(p+28);
        limit_owner=e05_zero(p+32,32)&&limit_store.valid&&e25_equal(x,limit_store.settings);
        if(limit_owner)status=E10_OK;
    }else if(op==E25_CONFIG){
        e15_revoke(&arm);
        E25Settings x=e25_unpack(arg,sw_get32(p+20));x.col_dv=sw_get32(p+24);x.blank_us=sw_get32(p+28);
        if(!e05_zero(p+32,32)||!e25_settings_valid(x))status=E10_INVALID;
        else if(ctl.state==E10_INHIBITED&&!cal_wait&&!arm.calibration&&!shadow.pending&&shadow.configured_id){
            if(limit_store.valid&&e25_equal(x,limit_store.settings))status=E10_OK;
            else if(e26_available()){limit_owner=false;limit_next=x;save_pending=3;status=E10_OK;}
        }
    }else if(op==E25_ACK){
        if(e05_zero(p+20,44)&&arg&&!(arg&~E25_ALL)){e25_ack(&limits,(uint8_t)arg);status=E10_OK;}
    }else if(op==E11_CAL_SAVE||op==E11_CAP_SAVE){
        e15_revoke(&arm);save_result=0;
        uint32_t token=sw_get32(p+20);
        status=E10_INVALID;
        if(ctl.state!=E10_INHIBITED||cal_wait||shadow.pending||!shadow.configured_id)status=E10_DENIED;
        else if(e05_zero(p+24,40)&&op==E11_CAP_SAVE&&token==0&&arg==shadow.configured[3]&&sw_cap_valid(arg)){
            if(arg==nv.cap){status=E10_OK;save_result=1;}
            else if(e26_available()){nv_next=nv;nv_next.cap=arg;save_pending=2;status=E10_OK;}
        }
        else if(e05_zero(p+24,40)&&e26_available()&&nv.generation<UINT32_MAX){
            nv_next=nv;
            if(op==E11_CAL_SAVE&&arm.calibration&&arg&&(arg==2u||(arg&~5u)==0)&&(preview_mask&arg)==arg&&token==preview_id){
                for(unsigned i=0;i<2;++i)if(arg&(1u<<(2*i)))nv_next.fit[i]=candidate[i];
                if(arg&2u){nv_next.izero=izero;nv_next.ihigh=ihigh;nv_next.iref=iref;}
                nv_next.mask|=arg;status=E10_OK;
            }
            if(status==E10_OK){++nv_next.generation;save_pending=1;save_result=0;clear_preview();}
        }
    }
    ctl.last_cmd=id;ctl.cmd_op=op;ctl.cmd_result=status;
}
static __attribute__((optimize("O2"))) void link_poll(void)
{
    apply_service();uint32_t n=link_rx_available();if(n>32u)n=32u;
    for(uint32_t i=0;i<n;++i){
        if((i&7u)==0u&&acq_ready())break;
        SWFrame f;
        uint8_t st=sw_byte(&rx_parser,link_rx_byte(),(uint16_t)last_ms,&f);
        if(st==SW_NONE)continue;
        if(st!=SW_OK){++diag_rx[st==SW_CRC_ERROR?D_CRC:st==SW_FRAME_ERROR?D_FRAME:D_TYPE];if(ctl.peer&&!e20_recover(&rx_recovery,last_ms,E20_WIRE,1u))lose_peer(D_WIRE);continue;}
        ++diag_rx[D_RX];
        if(e10_packet_valid(&f)&&sw_get32(f.p+4)==E10_HELLO){
            control_receive(&f);continue;
        }
        if(!ctl.peer||f.boot!=ctl.peer)continue;
        if((uint32_t)(f.uptime-rx_uptime)>=0x80000000u){++diag_rx[D_DUP];lose_peer(D_SEQUENCE);continue;}
        if(f.seq!=(uint16_t)rx_seq){
            uint16_t d=(uint16_t)(f.seq-rx_seq);
            if(d<0x8000u){diag_rx[D_GAP]+=d;if(!e20_recover(&rx_recovery,last_ms,E20_GAP,d)){lose_peer(D_SEQUENCE);continue;}}
            else{++diag_rx[D_DUP];lose_peer(D_SEQUENCE);continue;}
        }
        rx_seq=(uint16_t)(f.seq+1u);rx_uptime=f.uptime;
        if(f.type==SW_SETTINGS){++work.rx_frames;settings_receive(&f);}
        else if(e10_packet_valid(&f))control_receive(&f);
        else {++diag_rx[D_TYPE];lose_peer(D_WIRE);}
    }
    (void)link_rx_available();
    uint32_t hw_cause=link_uart_cause;
    if(link_rx_hw_bad){
        uart_cause=hw_cause;uart_cause_ms=last_ms;if(!first_uart_cause)first_uart_cause=uart_cause;
        if(ctl.peer&&!e20_recover(&rx_recovery,last_ms,E20_UART,link_rx_hw_bad)){uart_stop_cause=uart_cause;lose_peer(D_UART);}
        link_rx_hw_bad=link_uart_cause=0;
    }
    if(link_rx_dma_bad||link_rx_overruns||link_rx_snap_bad){
        /* Stop RX IRQ before sampling and clearing its latched cause. */
        NVIC_DisableIRQ(DMA1_Channel4_IRQn);
        uart_cause=(link_dma_cause<<4)|(link_rx_snap_bad?256u:0u)|(link_rx_overruns?512u:0u);
        uart_cause|=hw_cause;
        uart_cause_ms=last_ms;link_dma_cause=0;if(!first_uart_cause)first_uart_cause=uart_cause;
        if(ctl.peer){uart_stop_cause=uart_cause;lose_peer(D_UART);}
        link_rx_stop();link_rx_start();LL_GPIO_SetPinMode(GPIOB,LL_GPIO_PIN_6,LL_GPIO_MODE_ALTERNATE);rx_parser=(SWParser){0};
    }
    work.link_rx_peak=link_rx_peak;
}
static __attribute__((optimize("Os"))) void status_packet(uint32_t now){
    uint8_t p[64];e10_packet(p,E10_STATUS,ctl.peer,ctl.last_cmd);
    const uint32_t words[]={ctl.state,ctl.cmd_result,ctl.cmd_op,shadow.configured_id,shadow.pending,fault,
        frontier,work.pulses_measured,edge.rises,edge.falls,(GPIOA->IDR&LAMP_EN_Pin)==0,(link_epoch&0x3fffffffu)|(arm.calibration?0x40000000u:0u)|(arm.token?0x80000000u:0u)};
    for(unsigned i=0;i<12;++i)sw_put32(p+16+4*i,words[i]);
    offer(0,SW_CONTROL,p,0,now);
}
static __attribute__((optimize("Os"))) void raw_packet(uint32_t now){
    uint8_t p[64];e10_packet(p,E10_RAW,ctl.peer,raw_serial);
    const uint32_t words[]={last_raw_n,raw_mean[0],raw_mean[1],raw_mean[2],raw_minmax[0],raw_minmax[1],raw_minmax[2],
        width_ticks_last,period_ticks_last,work.last_ipeak,work.last_bus_last,work.last_col_peak};
    for(unsigned i=0;i<12;++i)sw_put32(p+16+4*i,words[i]);
    offer(0,SW_CONTROL,p,0,now);
}
static __attribute__((optimize("Os"))) void nv_packet(uint32_t now){
    uint8_t p[64];e10_packet(p,E11_NV_STATUS,ctl.peer,++nv_serial);
    const uint32_t words[]={nv.cap,nv.mask,nv.generation,zero_mask,preview_mask,preview_id,
        scale_mask,scaled[0],scaled[1],nv_slot,save_result,pin_bad};
    for(unsigned i=0;i<12;++i)sw_put32(p+16+4*i,words[i]);
    offer(0,SW_CONTROL,p,0,now);
}
static __attribute__((optimize("Os"))) void cal_info_packet(uint32_t now){
    uint8_t p[64];e10_packet(p,E11_CAL_INFO,ctl.peer,nv.generation);
    /* Endpoint summary for diagnostics, not the multipoint gain. */
    E13Fit *b=&nv.fit[0],*c=&nv.fit[1];
    const uint32_t words[]={nv.mask,nv.cap,b->p[0].raw,b->p[b->n?b->n-1u:0].raw,b->p[b->n?b->n-1u:0].mv,
        c->p[0].raw,c->p[c->n?c->n-1u:0].raw,c->p[c->n?c->n-1u:0].mv,pin_hi_seen,pin_lo_seen,pin_bad,raw_serial};
    for(unsigned i=0;i<12;++i)sw_put32(p+16+4*i,words[i]);
    offer(0,SW_CONTROL,p,0,now);
}
/* One report per diagnostic interval, round-robin, so no burst
 * of four extra frames can exhaust the existing high-priority queue.
 * Flags: channel bit 1/4, candidate bit 8, mathematically valid bit 16.
 * id is flash generation for stored points, preview token for candidate. */
static __attribute__((optimize("Os"))) void fit_packet(uint32_t now){
    unsigned k=fit_turn&3u,i=k&1u,draft=k>>1;
    uint32_t bit=1u<<(2*i);
    E13Fit *f=draft?&candidate[i]:&nv.fit[i];
    if(fit_chunk*4u>=f->n)fit_chunk=0;
    uint32_t valid=(draft?preview_mask:nv.mask)&bit;
    uint8_t p[64];e10_packet(p,E13_CAL_POINTS,ctl.peer,draft?preview_id:nv.generation);
    sw_put32(p+16,bit|(draft?8u:0u)|(valid?16u:0u)|(fit_chunk<<5));
    sw_put32(p+20,f->n);sw_put32(p+24,f->gain);sw_put32(p+28,f->maxerr);
    for(unsigned j=0;j<4&&fit_chunk*4u+j<f->n;++j){
        unsigned n=fit_chunk*4u+j;
        sw_put32(p+32+8*j,f->p[n].raw);sw_put32(p+36+8*j,f->p[n].mv);
    }
    if(++fit_chunk*4u>=f->n){fit_chunk=0;++fit_turn;}
    offer(0,SW_CONTROL,p,0,now);
}
static __attribute__((optimize("Os"))) void scale_packet(uint32_t now){
    uint32_t extrap=0;
    for(unsigned i=0;i<2;++i){
        const E13Fit *f=&nv.fit[i];uint32_t bit=1u<<(2*i);
        if((scale_mask&bit)&&f->n&&raw_mean[2*i]>f->p[f->n-1u].raw)extrap|=bit;
    }
    uint8_t p[64];e10_packet(p,E14_SCALE,ctl.peer,raw_serial);
    const uint32_t words[]={nv.generation,raw_mean[0],raw_mean[2],scale_mask&1u?scaled[0]:0,scale_mask&4u?scaled[1]:0,scale_mask,extrap,raw_mean[1],e15_current_ma(raw_mean[1],nv.izero,nv.ihigh,nv.iref),nv.izero,nv.ihigh,nv.iref};
    for(unsigned i=0;i<12;++i)sw_put32(p+16+4*i,words[i]);
    offer(0,SW_CONTROL,p,0,now);
}

static __attribute__((optimize("Os"))) void engineering_packet(uint32_t now){
    uint8_t p[64];e10_packet(p,E16_MEASURE,ctl.peer,eng_id);
    uint32_t flags=eng.flags, power_valid=energy_window.ready&&energy_window.valid&&
        (nv.mask&1u)&&nv.generation&&shadow.configured_id&&!shadow.pending&&shadow.configured[3]==nv.cap&&!fault;
    if(fault)flags=0;
    const uint32_t words[]={nv.generation,flags,flags&1u?eng.pre_dv:0,flags&2u?eng.post_dv:0,flags&4u?eng.i_da:0,flags&8u?eng.energy_mj:0,
        pulse_ms,energy_window.end,power_valid?energy_window.power_dw:0,
        energy_window.done_count,energy_window.done_bad,power_valid};
    for(unsigned i=0;i<12u;++i)sw_put32(p+16+4*i,words[i]);
    offer(0,SW_CONTROL,p,0,now);
}
static __attribute__((optimize("Os"))) void e17_packet(uint32_t now){
    uint8_t p[64];e10_packet(p,E17_MEASURE,ctl.peer,eng_id);
    uint32_t flags=e17_flags, next_mj=0;
    bool ok=!fault&&e17_config&&shadow.configured_id==e17_config&&!shadow.pending&&nv.generation&&
        (nv.mask&1u)&&shadow.configured[3]==nv.cap;
    if(rolling.ready)flags|=E17_READY;
    bool power=ok&&rolling.ready&&!rolling.bad&&!rolling.overflow;
    if(power)flags|=E17_POWER;
    bool context=ok&&ctl.state==E10_RUNNING&&e17_accept==timing.accepted&&e17_peer==ctl.peer;
    uint32_t reason=e35_next_value(&display_next,&nv.fit[0],nv.cap,e17_history_epoch,
        frontier,shadow.configured[0],context,history_ready&&residual.n,&next_mj);
    if(reason==E33_NEXT_OK)flags|=E17_NEXT;
    if(fault)flags=0;
    flags|=reason<<8;
    /* Keep existing bits/values unchanged; new upper nibbles explain
       invalidity for diagnostics without affecting either protection path. */
    flags|=(uint32_t)(eng_id?e40_iv_status:E40_EMPTY)<<16;
    flags|=e40_power_reason(ok,&rolling,false)<<20;
    flags|=e40_power_reason(ok&&(nv.mask&7u)==7u,&rolling,true)<<24;
    const uint32_t words[]={nv.generation,flags,flags&E17_IV?e17_iv_mj:0,flags&E17_PRED?e17_pred_mj:0,
        e17_previous_mean,e17_previous_n,rolling.end,rolling.duration,rolling.n,rolling.bad,
        flags&E17_POWER?e17_power(&rolling):0,flags&E17_NEXT?next_mj:0};
    for(unsigned i=0;i<12u;++i)sw_put32(p+16+4*i,words[i]);
    offer(0,SW_CONTROL,p,0,now);
}
static __attribute__((optimize("Os"))) void e18_packet(uint32_t now){
    uint8_t p[64];e10_packet(p,28u,ctl.peer,eng_id);
    bool ok=!fault&&e17_config&&shadow.configured_id==e17_config&&!shadow.pending&&
        nv.generation&&(nv.mask&7u)==7u&&shadow.configured[3]==nv.cap;
    bool power=ok&&rolling.ready&&!rolling.lamp_bad&&!rolling.overflow;
    uint32_t flags=(power?1u:0u)|(!fault&&eng_id?e18_col_flags:0u);
    const uint32_t words[]={flags,power?e18_lamp_power(&rolling):0u,
        flags&2u?e18_col_on:0u,flags&4u?e18_col_off:0u,
        rolling.end,rolling.duration,rolling.n,rolling.lamp_bad,nv.generation,eng.raw_pre,eng.raw_post,e30_iv_bad};
    for(unsigned i=0;i<12;++i)sw_put32(p+16+4*i,words[i]);
    offer(0,SW_CONTROL,p,0,now);
}
static Result run_stats;
static __attribute__((optimize("Os"))) void e17_fault_packet(uint32_t now){
    uint8_t p[64];e10_packet(p,E17_FAULT,ctl.peer,fault);
    const uint32_t words[]={work.capture_bad,edge_overflow,work.edge_order_bad,
        work.dropped[0],work.dropped[1],work.dropped[2],work.dropped[3],
        work.high_peak,work.wave_peak,work.cap_peak,run_stats.max_block_cycles,work.max_load_cycles};
    for(unsigned i=0;i<12u;++i)sw_put32(p+16+4*i,words[i]);
    offer(0,SW_CONTROL,p,0,now);
}
static __attribute__((optimize("Os"))) void metrics_packet(uint32_t now){
    uint8_t p[64];e10_packet(p,E10_METRICS,ctl.peer,++metrics_id);
    const uint32_t words[]={run_stats.status,run_stats.max_block_cycles,run_stats.max_process_cycles,run_stats.max_dma_lag,
        timing.width_bad+timing.period_bad+timing.arr_bad+timing.stage_bad+pin_bad+edge.overrun+edge.scan_count_bad+edge_overflow+work.edge_order_bad,
        rx_total_errors,tx_irq_errors,work.dropped[0]+work.dropped[1]+work.dropped[2]+work.dropped[3],
        work.wave_samples,work.capture_edges,timing.commits,timing.changes};
    for(unsigned i=0;i<12;++i)sw_put32(p+16+4*i,words[i]);
    offer(0,SW_CONTROL,p,0,now);
}
static __attribute__((optimize("O2"))) int due(uint32_t now,uint32_t *next,uint32_t delta)
{
    if((int32_t)(now-*next)<0)return 0;
    *next+=delta;
    if((int32_t)(now-*next)>=0){++work.schedule_missed;*next=now+delta;}
    return 1;
}
static inline bool control_room(unsigned n){
    return e26_room(tx_high.head,tx_high.tail,E04_QCAP,n);
}
static __attribute__((optimize("O2"))) void comm_service(void)
{
    uint32_t t=DWT->CYCCNT,now=t;last_ms=e10_clock(&clock_ms,t);
    #define ACQ_YIELD(stage) do {comm_stage=(stage);if(acq_ready())goto done;} while(0)
    ACQ_YIELD(1u);apply_service();tx_service();
    ACQ_YIELD(2u);
    if(ctl.peer&&DWT->CYCCNT-last_request>SYNC_CLOCK/2u){++diag_rx[D_TIMEOUT];lose_peer(D_HEARTBEAT);}
    link_poll();
    ACQ_YIELD(3u);
    if(shadow.configured[3]!=cap_candidate){cap_candidate=shadow.configured[3];cap_since=last_ms;}
    if(!fault&&!save_pending&&ctl.peer&&ctl.state==E10_INHIBITED&&!arm.calibration&&!arm.token&&!cal_wait&&!shadow.pending&&shadow.configured_id&&sw_cap_valid(cap_candidate)&&cap_candidate!=nv.cap&&e26_available()&&last_ms-cap_since>=1500u){nv_next=nv;nv_next.cap=cap_candidate;save_pending=2;}
    ACQ_YIELD(4u);
    if(control_room(2u)&&due(now,&next_tele,SYNC_CLOCK/20u)){
        uint8_t p[110]={0};if(shadow.configured_id||shadow.pending)sw_request_report(&shadow,p);
        p[22]=ctl.state==E10_RUNNING||ctl.state==E10_ARMED||ctl.state==E10_STOPPING?2u:3u;p[23]|=8u|16u;sw_put16(p+24,(uint16_t)fault);
        uint16_t valid=0;
        if(raw_valid&&(scale_mask&1u)){
            valid|=1u;sw_put32(p+52,scaled[0]);sw_put32(p+36,raw_ms);
        }
        /* Width is a completed edge-to-edge measurement, not an output state. */
        uint32_t width=width_ticks_last,period=period_ticks_last;
        uint16_t timing_valid=e32_timing_valid(fault,ctl.state==E10_RUNNING,width,period);
        if(timing_valid){
            valid|=timing_valid;sw_put32(p+96,(width+SYNC_CYCLES_US/2u)/SYNC_CYCLES_US);
            if(timing_valid&(1u<<12))sw_put32(p+100,(uint32_t)((100ULL*SYNC_CLOCK)/period));
            if(!(valid&1u)||(uint32_t)(last_ms-pulse_ms)>(uint32_t)(last_ms-raw_ms))sw_put32(p+36,pulse_ms);
        }
        sw_put16(p+26,valid);
        offer(0,SW_TELEMETRY,p,0,now);status_packet(now);
    }
    if(!control_room(2u)&&(int32_t)(now-next_tele)>=0)++control_deferred;
    ACQ_YIELD(5u);
    if(due(now,&next_diag,SYNC_CLOCK/5u))diag_pending|=63u;
    /* Spread formerly grouped diagnostic packet construction over loops. */
    if(diag_pending&&control_room(1u+E26_CONTROL_RESERVE)){
        uint32_t bit=diag_pending&(~diag_pending+1u);diag_pending&=~bit;
        switch(bit){
        case 1u:if(raw_valid)raw_packet(now);break;
        case 2u:metrics_packet(now);break;
        case 4u:nv_packet(now);break;
        case 8u:cal_info_packet(now);break;
        case 16u:fit_packet(now);break;
        case 32u:if(raw_valid)scale_packet(now);break;
        default:break;
        }
    }
    ACQ_YIELD(6u);
    if(arm.token&&(uint32_t)(last_ms-arm.issued)>=30000u)e15_revoke(&arm);
    if(cal_wait&&(ctl.state!=E10_INHIBITED||fault||!arm.calibration)){reply_cal(cal_id,cal_mask,cal_ref,E10_DENIED);cal_wait=0;}
    if(cal_wait&&(int32_t)(raw_serial-cal_serial)>=0){reply_cal(cal_id,cal_mask,cal_ref,E10_OK);cal_wait=0;}
    if(cal_pending&&control_room(1u+E26_CONTROL_RESERVE)){offer(0,SW_CONTROL,cal_result,0,now);cal_pending=0;}
    ACQ_YIELD(7u);
    /* Stagger engineering reports from the eight-frame diagnostic burst. */
    if(control_room(1u+E26_CONTROL_RESERVE)&&due(now,&next_eng,SYNC_CLOCK/5u))engineering_packet(now);
    ACQ_YIELD(8u);
    if(control_room(1u+E26_CONTROL_RESERVE)&&due(now,&next_e17,SYNC_CLOCK/5u)){
        if(fault){
            static bool edge_report;
            if(edge_report){
                uint8_t p[64];e10_packet(p,34u,ctl.peer,fault);
                const uint32_t words[]={timing.width_bad,timing.period_bad,timing.arr_bad,timing.stage_bad,
                    edge.overrun,edge.scan_count_bad,pin_bad,timing.max_width_error,timing.max_period_error,
                    edge.max_entry_cnt,edge.max_isr_cycles,width_ticks_last};
                for(unsigned k=0;k<12u;++k)sw_put32(p+16+4*k,words[k]);
                offer(0,SW_CONTROL,p,0,now);
            }else e17_fault_packet(now);
            edge_report=!edge_report;
        }else e17_packet(now);
    }
    ACQ_YIELD(9u);
    if(control_room(1u+E26_CONTROL_RESERVE)&&!fault&&due(now,&next_e18,SYNC_CLOCK/5u))e18_packet(now);
    ACQ_YIELD(10u);
    if(control_room(1u+E26_CONTROL_RESERVE)&&due(now,&next_linkdiag,SYNC_CLOCK)){
        uint8_t p[64];e10_packet(p,E19_DIAG,ctl.peer,disarm_reason);
        for(unsigned i=0;i<8;++i)sw_put32(p+16+4*i,diag_rx[i]);
        sw_put32(p+48,E19_MAIN_VERSION|(E19_MAIN_CAPS<<24));sw_put32(p+52,reset_csr|(E39_CONTRACT<<16));
        sw_put32(p+56,disarm_ms);sw_put32(p+60,disarm_pulses);offer(0,SW_CONTROL,p,0,now);
    }
    ACQ_YIELD(11u);
    if(control_room(1u+E26_CONTROL_RESERVE)&&due(now,&next_timing,SYNC_CLOCK)){
        uint8_t p[64];e10_packet(p,E21_TIMING,ctl.peer,fault);
        const uint32_t words[]={late_stage,late_flags,late_count,late_frontier,late_timer,late_cycles,
            late_stage?late_comm_cycles:last_comm_cycles,work.max_comm_cycles,max_entry_lag,late_entry_lag,late_stage?late_comm_stage:last_comm_stage,run_stats.max_block_cycles};
        for(unsigned i=0;i<12u;++i)sw_put32(p+16+4*i,words[i]);
        offer(0,SW_CONTROL,p,0,now);
    }
    ACQ_YIELD(12u);
    if(control_room(1u+E26_CONTROL_RESERVE)&&due(now,&next_transport,SYNC_CLOCK)){
        uint8_t p[64];e10_packet(p,E23_TRANSPORT,ctl.peer,fault);
        const uint32_t words[]={tx_chain_starts,tx_idle_starts,tx_irq_count,tx_wire_bytes,
            work.high_peak,work.wave_peak,work.cap_peak,work.dropped[0],work.dropped[1],
            work.dropped[2],work.dropped[3],tx_pipe.head-tx_pipe.tail};
        for(unsigned i=0;i<12u;++i)sw_put32(p+16+4*i,words[i]);
        offer(0,SW_CONTROL,p,0,now);
    }
    ACQ_YIELD(16u);
    if(control_room(1u+E26_CONTROL_RESERVE)&&due(now,&next_limits,SYNC_CLOCK)){
        uint8_t p[64];e10_packet(p,E25_STATUS,ctl.peer,limit_store.next);
        const uint32_t words[]={limit_store.settings.energy_mj,limit_store.settings.power_dw,e30_col_pack(limit_store.settings),
            (limit_store.valid?E25_SAVE:0u)|(!e26_available()?E25_FULL:0u)|(limit_store.settings.blank_us<<2),
            limits.limit.active,limits.limit.latched,limits.limit.unknown,
            limits.invalid_active,limits.invalid_latched,e25_trip(&limits,limit_store.settings),pulse_queue_peak,control_deferred};
        for(unsigned k=0;k<12u;++k)sw_put32(p+16+4*k,words[k]);
        offer(0,SW_CONTROL,p,0,now);
    }
    ACQ_YIELD(17u);
    if(control_room(1u+E26_CONTROL_RESERVE)&&due(now,&next_uart_detail,SYNC_CLOCK)){
        uint8_t p[64];e10_packet(p,41u,ctl.peer,uart_cause|(first_uart_cause<<16));
        const uint32_t words[]={link_uart_counts[0],link_uart_counts[1],link_uart_counts[2],link_uart_counts[3],
            link_dma_counts[0],link_dma_counts[1],link_dma_counts[2],link_dma_counts[3],
            link_snap_total,link_ring_total,uart_cause_ms,arm_blockers()|(uart_stop_cause<<16)};
        for(unsigned k=0;k<12u;++k)sw_put32(p+16+4*k,words[k]);
        offer(0,SW_CONTROL,p,0,now);
    }
    ACQ_YIELD(18u);
    if(pulse_n&&(uint32_t)(now-pulse_since)>=SYNC_CLOCK/25u)pulse_flush(now);
    ACQ_YIELD(13u);
    if(wave_n&&(uint32_t)(now-wave_since)>=SYNC_CLOCK/25u)wave_flush(now);
    ACQ_YIELD(14u);capture_service();
    ACQ_YIELD(15u);tx_service();
done:
    last_comm_cycles=DWT->CYCCNT-t;last_comm_stage=comm_stage;
    if(active_adc&&last_comm_cycles>work.max_comm_cycles)work.max_comm_cycles=last_comm_cycles;
#undef ACQ_YIELD
}
static void work_reset(void)
{
    shadow=(SWRequest)SW_REQUEST_INITIAL;
    work.baud=E10_BAUD;work.wave_hz=E10_WAVE_HZ;work.rx_hz=E10_RX_HZ;
    work.pulse_stream=1;work.capture_hz=2u;work.pulse_samples_min=UINT32_MAX;
    wave_step=e04_wave_step(E10_WAVE_HZ);work.link_hash=LINK_HASH_INIT;
}
static int adc_stop(void)
{
    if(LL_ADC_REG_IsConversionOngoing(ADC2)) {
        LL_ADC_REG_StopConversion(ADC2);
        uint32_t t=DWT->CYCCNT;
        while(LL_ADC_REG_IsConversionOngoing(ADC2))
            if((uint32_t)(DWT->CYCCNT-t)>S_TIMEOUT_TICKS)return 0;
    }
    LL_DMA_DisableChannel(DMA1,LL_DMA_CHANNEL_2);
    if(LL_ADC_IsEnabled(ADC2)) {
        LL_ADC_Disable(ADC2);
        uint32_t t=DWT->CYCCNT;
        while(LL_ADC_IsEnabled(ADC2))
            if((uint32_t)(DWT->CYCCNT-t)>S_TIMEOUT_TICKS)return 0;
    }
    LL_DMA_ClearFlag_GI2(DMA1);
    return 1;
}
static int adc_arm(void)
{
    LL_ADC_REG_SetTriggerSource(ADC2,LL_ADC_REG_TRIG_EXT_TIM3_TRGO);
    LL_ADC_REG_SetTriggerEdge(ADC2,LL_ADC_REG_TRIG_EXT_RISING);
    LL_DMA_ClearFlag_GI2(DMA1);
    LL_DMA_ConfigAddresses(DMA1,LL_DMA_CHANNEL_2,
        LL_ADC_DMA_GetRegAddr(ADC2,LL_ADC_DMA_REG_REGULAR_DATA),
        (uint32_t)dma,LL_DMA_DIRECTION_PERIPH_TO_MEMORY);
    LL_DMA_SetDataLength(DMA1,LL_DMA_CHANNEL_2,SYNC_WORDS);
    LL_DMA_EnableChannel(DMA1,LL_DMA_CHANNEL_2);
    LL_ADC_ClearFlag_ADRDY(ADC2);LL_ADC_ClearFlag_OVR(ADC2);LL_ADC_ClearFlag_EOS(ADC2);
    LL_ADC_Enable(ADC2);
    uint32_t t=DWT->CYCCNT;
    while(!LL_ADC_IsActiveFlag_ADRDY(ADC2))
        if((uint32_t)(DWT->CYCCNT-t)>S_TIMEOUT_TICKS)return 0;
    if(col_ready&&limit_store.settings.col_dv){
        ADC2->TR1=(uint32_t)col_upper<<ADC_TR1_HT1_Pos;
        ADC2->CFGR=(ADC2->CFGR&~ADC_CFGR_AWD1CH)|ADC_CFGR_AWD1SGL|ADC_CFGR_AWD1EN|(3u<<ADC_CFGR_AWD1CH_Pos);
    }
    LL_ADC_REG_StartConversion(ADC2);return 1;
}
static void timer_config(const SyncPlan *p)
{
    NVIC_DisableIRQ(TIM2_IRQn);
    LL_APB1_GRP1_ForceReset(LL_APB1_GRP1_PERIPH_TIM2|LL_APB1_GRP1_PERIPH_TIM3|LL_APB1_GRP1_PERIPH_TIM4);
    LL_APB1_GRP1_ReleaseReset(LL_APB1_GRP1_PERIPH_TIM2|LL_APB1_GRP1_PERIPH_TIM3|LL_APB1_GRP1_PERIPH_TIM4);
    TIM2->PSC=SYNC_TIMER_DIV-1u;TIM2->ARR=p->low;TIM2->EGR=TIM_EGR_UG;TIM2->SR=0;
    /* no ARR preload, 42.5 MHz timer counter, unchanged ARR-update ordering */
    TIM2->CNT=p->low;
    TIM3->PSC=0;TIM3->ARR=SYNC_PERIOD-1u;TIM3->EGR=TIM_EGR_UG;TIM3->SR=0;
    TIM3->CR2=LL_TIM_TRGO_UPDATE;
    /* TIM4 external clock mode 1, TIM3_TRGO via ITR2. Counts ADC trigger
     * events modulo 65536; no interrupt/capture/physical output. */
    TIM4->PSC=0;TIM4->ARR=65535u;TIM4->EGR=TIM_EGR_UG;TIM4->SR=0;
    TIM4->SMCR=LL_TIM_TS_ITR2|TIM_SMCR_SMS_0|TIM_SMCR_SMS_1|TIM_SMCR_SMS_2;
    TIM4->CR1=TIM_CR1_CEN;
}
static void pulse_start(void)
{
    NVIC_ClearPendingIRQ(TIM2_IRQn);
    TIM2->DIER=TIM_DIER_UIE;
    NVIC_EnableIRQ(TIM2_IRQn);
    TIM2->CR1=TIM_CR1_CEN;
}
static void stop_timers(void)
{
    NVIC_DisableIRQ(TIM2_IRQn);
    TIM2->DIER=0;TIM2->CR1=0;TIM2->SR=0;if(col_ready)col_gate_off();
    TIM3->CR1=0;TIM4->CR1=0;dummy_low();lamp_low();
    NVIC_ClearPendingIRQ(TIM2_IRQn);
}

/* Mirrors full scan data for delayed edge-window extraction; full-rate
 * statistics as in E01C, using 32-bit block and 64-bit run sums. */
#define ACC(c,val) do{uint32_t x=(val);if(x<mn##c)mn##c=x;if(x>mx##c)mx##c=x;sum##c+=x;sq##c+=x*x;row[c]=(uint16_t)x;}while(0)
static __attribute__((optimize("O2"),noinline))
void process_block(Stats *a,uint32_t off,uint32_t base)
{
    uint32_t mn0=a->min[0],mn1=a->min[1],mn2=a->min[2];
    uint32_t mx0=a->max[0],mx1=a->max[1],mx2=a->max[2];
    uint32_t sum0=0,sum1=0,sum2=0,sq0=0,sq1=0,sq2=0;
    const volatile uint16_t *p=&dma[off];
    uint16_t (*dst)[3]=&mirror[base&(SYNC_MIRROR-1u)];
    for(uint32_t k=0;k<SYNC_HALF;++k,p+=3,++dst) {
        uint16_t *row=*dst;
        ACC(0,p[0]);ACC(1,p[1]);ACC(2,p[2]);
    }
    a->min[0]=mn0;a->min[1]=mn1;a->min[2]=mn2;
    a->max[0]=mx0;a->max[1]=mx1;a->max[2]=mx2;
    a->sum[0]+=sum0;a->sum[1]+=sum1;a->sum[2]+=sum2;
    a->sumsq[0]+=sq0;a->sumsq[1]+=sq1;a->sumsq[2]+=sq2;
}
#undef ACC
static int validate_count(Result *r)
{
    for(unsigned i=0;i<12u;++i) {
        uint16_t a=(uint16_t)TIM4->CNT;
        uint32_t rem=DMA1_Channel2->CNDTR;
        uint16_t b=(uint16_t)TIM4->CNT;
        if(a!=b)continue;
        uint32_t n=sync_extend(frontier,a),lead=n-frontier;
        uint32_t lag=sync_dma_lag(a,rem);
        if(lead<SYNC_HALF || lead>SYNC_RING || lag>1u)return 0;
        if(lead>r->max_trigger_lead)r->max_trigger_lead=lead;
        if(lag>r->max_dma_lag)r->max_dma_lag=lag;
        return 1;
    }
    return 0;
}
static uint32_t block(Result *r,Stats *a,uint32_t *last)
{
    uint32_t ht=LL_DMA_IsActiveFlag_HT2(DMA1),tc=LL_DMA_IsActiveFlag_TC2(DMA1);
    uint32_t now=DWT->CYCCNT;
    if(LL_ADC_IsActiveFlag_OVR(ADC2))return S_ADC_OVR;
    if(LL_DMA_IsActiveFlag_TE2(DMA1))return S_DMA;
    if(!ht&&!tc) return (uint32_t)(now-*last)>S_TIMEOUT_TICKS?S_TIMEOUT:S_RUNNING;
    uint32_t lead=sync_extend(frontier,(uint16_t)TIM4->CNT)-frontier;
    uint32_t lag=lead>=SYNC_HALF?lead-SYNC_HALF:0u;
    if(lead<=SYNC_RING&&lag>max_entry_lag)max_entry_lag=lag;
    if((ht&&tc)||((frontier/SYNC_HALF)&1u?!tc:!ht)){
        late_note(ht&&tc?1u:2u,ht,tc,0u,lag);return S_LATE;
    }
    if(!validate_count(r))return S_COUNT;
    *last=now;
    if(ht)LL_DMA_ClearFlag_HT2(DMA1);else LL_DMA_ClearFlag_TC2(DMA1);
    uint32_t start=DWT->CYCCNT;
    process_block(a,ht?0u:SYNC_HALF*3u,frontier);
    uint32_t elapsed=DWT->CYCCNT-start;
    if(elapsed>r->max_process_cycles)r->max_process_cycles=elapsed;
    __DMB();frontier+=SYNC_HALF;
    uint32_t load_start=DWT->CYCCNT;
    if(++raw_blocks==E10_RAW_BLOCKS){
        last_raw_n=E10_RAW_BLOCKS*SYNC_HALF;
        for(unsigned c=0;c<3;++c){raw_mean[c]=(uint32_t)((1000u*a->sum[c])/last_raw_n);
            raw_minmax[c]=(a->max[c]<<16)|a->min[c];}
        *a=(Stats){.min={4095,4095,4095}};raw_blocks=0;raw_valid=1;++raw_serial;raw_ms=last_ms;
        scale_mask=0;
        for(unsigned i=0;i<2;++i){unsigned c=2*i;uint32_t bit=1u<<c;
            if((nv.mask&bit)&&(raw_minmax[c]>>16)<4095u&&e13_scale(&nv.fit[i],raw_mean[c],&scaled[i]))scale_mask|=bit;
        }
    }
    if(frontier>=2u*SYNC_HALF)history_ready=1;
    /* Service a completed UART frame between ADC copy and the expensive
       classified work. Otherwise wire idle time scales with full block cost. */
    tx_service();
    if(history_ready)work_block(frontier-2u*SYNC_HALF);
    uint32_t load_dt=DWT->CYCCNT-load_start;
    if(load_dt>work.max_load_cycles)work.max_load_cycles=load_dt;
    elapsed=DWT->CYCCNT-start;
    if(elapsed>r->max_block_cycles)r->max_block_cycles=elapsed;
    if(LL_ADC_IsActiveFlag_OVR(ADC2))return S_ADC_OVR;
    if(LL_DMA_IsActiveFlag_TE2(DMA1))return S_DMA;
    ht=LL_DMA_IsActiveFlag_HT2(DMA1);tc=LL_DMA_IsActiveFlag_TC2(DMA1);
    if(ht||tc){late_note(3u,ht,tc,elapsed,lag);return S_LATE;}
    return S_RUNNING;
}
static void run(void){
    Stats a={.min={4095,4095,4095}};SyncPlan p;
    if(!sync_plan(100u,20u,&p)){fault=S_PLAN;return;}
    high_arr=p.high;low_arr=p.low;active_adc=1;work_reset();timer_config(&p);
    edge.period_min=edge.width_min=UINT32_MAX;
    if(!uart_start(E10_BAUD)){fault=S_UART;return;}
    if(!adc_arm()){fault=S_INIT;return;}
    uint32_t last=DWT->CYCCNT;clock_ms.cycles=last;
    next_uart_detail=last+SYNC_CLOCK/16u;next_limits=last+7u*SYNC_CLOCK/8u;next_transport=last+5u*SYNC_CLOCK/8u;next_timing=last+3u*SYNC_CLOCK/8u;next_linkdiag=last+SYNC_CLOCK/8u;next_tele=next_diag=cap_next_tx=last;next_eng=last+SYNC_CLOCK/10u;next_e17=last+3u*SYNC_CLOCK/20u;next_e18=last+7u*SYNC_CLOCK/40u;TIM3->CR1=TIM_CR1_CEN;
    run_stats.status=S_RUNNING;
    watchdog_kick();E36Watchdog wdg={last_ms,frontier};
    for(;;){
        if(!fault){
            run_stats.status=block(&run_stats,&a,&last);
            if(run_stats.status!=S_RUNNING)fault=run_stats.status;
            else if(pin_bad||((ctl.state==E10_WAIT||ctl.state==E10_INHIBITED)&&(GPIOA->IDR&LAMP_EN_Pin)))fault=S_PIN;
            else if(tx_irq_errors||work.packet_bad)fault=S_UART;
            else if(work.capture_bad||edge_overflow||work.edge_order_bad||work.dropped[0]||work.dropped[1]||work.dropped[2]||work.dropped[3])fault=S_WORK;
            else if(timing.width_bad||timing.period_bad||timing.arr_bad||timing.stage_bad||edge.overrun||edge.scan_count_bad)fault=S_EDGE;
            if(fault){note_stop(D_FAULT);e15_revoke(&arm);stop_timers();active_adc=0;(void)adc_stop();ctl.state=E10_FAULT;pending_plan=0;raw_valid=0;scale_mask=0;}
        }
        if(col_stop){col_stop=0;note_stop(D_LIMIT);disarm_pulses=edge.falls;inhibit(E10_INHIBITED);}
        comm_service();
        if(save_pending&&!fault){
            stop_timers();active_adc=0;raw_valid=0;scale_mask=0;
            bool ok=adc_stop()&&watchdog_safe();
            if(ok){
                /* Fresh budget for one bounded, output-inhibited journal append.
                 * No refresh inside erase/program polling; interrupted append
                 * is handled by the existing two-page journal. */
                watchdog_kick();
                ok=e26_save(save_pending==3?&nv:&nv_next,save_pending==3?limit_next:limit_store.settings,
                            save_pending==3||limit_store.valid);
            }
            if(ok&&save_pending!=3)nv=nv_next;
            save_result=ok?1u:2u;
            ctl.cmd_result=ok?E10_OK:E10_INVALID;
            uint32_t begin=DWT->CYCCNT;
            if(watchdog_safe())watchdog_kick();
            /* Drain queued reports and publish verified save status, no new
               work; control_receive ignores commands during save. Reboot
               reestablishes fresh acquisition/ownership, never auto-arms. */
            while(DWT->CYCCNT-begin<SYNC_CLOCK/4u){
                uint32_t now=DWT->CYCCNT;last_ms=e10_clock(&clock_ms,now);
                tx_service();link_poll();
                if(control_room(2u)&&due(now,&next_tele,SYNC_CLOCK/20u)){status_packet(now);nv_packet(now);}
                tx_service();
                if(e36_watchdog_due(&wdg,last_ms,frontier,false,watchdog_safe()))watchdog_kick();
            }
            NVIC_SystemReset();
        }
        if(!fault&&ctl.state==E10_STOPPING&&finished){
            TIM2->DIER=0;NVIC_DisableIRQ(TIM2_IRQn);TIM2->SR=0;NVIC_ClearPendingIRQ(TIM2_IRQn);
            ctl.state=stop_target;
            if(shadow.pending&&pending_plan){
                high_arr=staged_high;low_arr=staged_low;applied_id=staged_id;pending_plan=0;apply_service();
            }
        }
        if(!fault&&ctl.state==E10_ARMED){
            /* Same initial TIM2 setup as E09; no force-update during RUNNING. */
            TIM2->CR1=0;TIM2->ARR=low_arr;TIM2->CNT=low_arr;TIM2->SR=0;
            residual=(E17History){0};display_next.present=false;++e17_history_epoch;
            e25_epoch(&limits,limit_store.settings);
            stop_requested=finished=0;natural_low=low_retimed=retime_id=0;period_valid=0;width_ticks_last=period_ticks_last=0;next_cap=0;
            ctl.state=E10_RUNNING;++timing.changes;pulse_start();
        }
        /* ADC progress plus completed foreground communication constitutes
         * the healthy loop. A diagnosed fault stays latched and reportable
         * only if timer stopped and physical pin is low. */
        if(e36_watchdog_due(&wdg,last_ms,frontier,!fault&&active_adc,
                            fault&&watchdog_safe()))watchdog_kick();
    }
}
int main(void)
{
    reset_csr=RCC->CSR>>24;RCC->CSR|=RCC_CSR_RMVF;
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
    lamp_low();LL_GPIO_SetPinOutputType(LAMP_EN_GPIO_Port,LAMP_EN_Pin,LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(LAMP_EN_GPIO_Port,LAMP_EN_Pin,LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinSpeed(LAMP_EN_GPIO_Port,LAMP_EN_Pin,LL_GPIO_SPEED_FREQ_HIGH);
    dummy_low();LL_GPIO_SetPinOutputType(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinSpeed(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_SPEED_FREQ_HIGH);
    watchdog_start();
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_PWR);
    LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SYSCFG|LL_APB2_GRP1_PERIPH_USART1);
    /* Actual HMI link: idle TX until test UART enabled. Supply UART stays analog. */
    link_rx_gpio();
    LL_GPIO_SetPinMode(GPIOA,LL_GPIO_PIN_2,LL_GPIO_MODE_ANALOG);
    LL_GPIO_SetPinMode(GPIOA,LL_GPIO_PIN_3,LL_GPIO_MODE_ANALOG);
    LL_PWR_DisableUCPDDeadBattery();SystemClock_Config();
    LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMAMUX1|LL_AHB1_GRP1_PERIPH_DMA1);
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_TIM2|LL_APB1_GRP1_PERIPH_TIM3|LL_APB1_GRP1_PERIPH_TIM4);
    NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
    NVIC_SetPriority(TIM2_IRQn,0);
    NVIC_SetPriority(ADC1_2_IRQn,0);NVIC_EnableIRQ(ADC1_2_IRQn);
    NVIC_SetPriority(DMA1_Channel3_IRQn,2);
    NVIC_SetPriority(DMA1_Channel4_IRQn,1);
    CoreDebug->DEMCR|=CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT=0;DWT->CTRL|=DWT_CTRL_CYCCNTENA_Msk;
    
    uint32_t t=DWT->CYCCNT;
    for(volatile unsigned i=0;i<100u;++i){}
    if(DWT->CYCCNT==t){fault=S_INIT;goto done;}
    e26_load(&nv);e25_epoch(&limits,limit_store.settings);
    e17_prepare(&iv_scale,&nv);
    col_ready=iv_scale.voltage[1].n&&e29_raw_upper(&iv_scale.voltage[1],col_voltage,iv_scale.voltage[1].hi,limit_store.settings.col_dv,&col_upper);
    MX_ADC2_Init();LL_mDelay(1);
    LL_ADC_StartCalibration(ADC2,LL_ADC_SINGLE_ENDED);t=DWT->CYCCNT;
    while(LL_ADC_IsCalibrationOnGoing(ADC2))
        if((uint32_t)(DWT->CYCCNT-t)>S_TIMEOUT_TICKS){fault=S_INIT;goto done;}
    LL_mDelay(1);
    run();
done:
    stop_timers();uart_stop();
    while(1){lamp_low();dummy_low();}
}

void SystemClock_Config(void)
{
  LL_FLASH_SetLatency(LL_FLASH_LATENCY_4);
  while(LL_FLASH_GetLatency() != LL_FLASH_LATENCY_4)
  {
  }
  LL_PWR_SetRegulVoltageScaling(LL_PWR_REGU_VOLTAGE_SCALE1);
  while(LL_PWR_IsActiveFlag_VOS()) {}
  LL_PWR_EnableRange1BoostMode();
  while(LL_PWR_IsActiveFlag_VOS()) {}
  LL_RCC_HSE_Enable();
   /* Wait till HSE is ready */
  while(LL_RCC_HSE_IsReady() != 1)
  {
  }

  LL_RCC_PLL_ConfigDomain_SYS(LL_RCC_PLLSOURCE_HSE, LL_RCC_PLLM_DIV_5, 85, LL_RCC_PLLR_DIV_2);
  LL_RCC_PLL_ConfigDomain_ADC(LL_RCC_PLLSOURCE_HSE, LL_RCC_PLLM_DIV_5, 85, LL_RCC_PLLP_DIV_3);
  LL_RCC_PLL_EnableDomain_SYS();
  LL_RCC_PLL_EnableDomain_ADC();
  LL_RCC_PLL_Enable();
   /* Wait till PLL is ready */
  while(LL_RCC_PLL_IsReady() != 1)
  {
  }

  LL_RCC_SetAHBPrescaler(LL_RCC_SYSCLK_DIV_2);
  LL_RCC_SetSysClkSource(LL_RCC_SYS_CLKSOURCE_PLL);
   /* Wait till System clock is ready */
  while(LL_RCC_GetSysClkSource() != LL_RCC_SYS_CLKSOURCE_STATUS_PLL)
  {
  }

  /* Insure 1us transition state at intermediate medium speed clock*/
  for (__IO uint32_t i = SYNC_CYCLES_US/2u; i !=0; i--);

  /* Set AHB prescaler*/
  LL_RCC_SetAHBPrescaler(LL_RCC_SYSCLK_DIV_1);
  LL_RCC_SetAPB1Prescaler(LL_RCC_APB1_DIV_1);
  LL_RCC_SetAPB2Prescaler(LL_RCC_APB2_DIV_1);

  LL_Init1msTick(SYNC_CLOCK);

  LL_SetSystemCoreClock(SYNC_CLOCK);
}


static void MX_ADC2_Init(void)
{

  /* USER CODE BEGIN ADC2_Init 0 */

  /* USER CODE END ADC2_Init 0 */

  LL_ADC_InitTypeDef ADC_InitStruct = {0};
  LL_ADC_REG_InitTypeDef ADC_REG_InitStruct = {0};
  LL_ADC_CommonInitTypeDef ADC_CommonInitStruct = {0};

  LL_GPIO_InitTypeDef GPIO_InitStruct = {0};

  LL_RCC_SetADCClockSource(LL_RCC_ADC12_CLKSOURCE_PLL);

  /* Peripheral clock enable */
  LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_ADC12);

  LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
  /**ADC2 GPIO Configuration
  PA4   ------> ADC2_IN17
  PA5   ------> ADC2_IN13
  PA6   ------> ADC2_IN3
  */
  GPIO_InitStruct.Pin = Mon_S1k_Pin;
  GPIO_InitStruct.Mode = LL_GPIO_MODE_ANALOG;
  GPIO_InitStruct.Pull = LL_GPIO_PULL_NO;
  LL_GPIO_Init(Mon_S1k_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = Mon_IL_Pin;
  GPIO_InitStruct.Mode = LL_GPIO_MODE_ANALOG;
  GPIO_InitStruct.Pull = LL_GPIO_PULL_NO;
  LL_GPIO_Init(Mon_IL_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = Mon_LMP_Pin;
  GPIO_InitStruct.Mode = LL_GPIO_MODE_ANALOG;
  GPIO_InitStruct.Pull = LL_GPIO_PULL_NO;
  LL_GPIO_Init(Mon_LMP_GPIO_Port, &GPIO_InitStruct);

  /* ADC2 DMA Init */

  /* ADC2 Init */
  LL_DMA_SetPeriphRequest(DMA1, LL_DMA_CHANNEL_2, LL_DMAMUX_REQ_ADC2);

  LL_DMA_SetDataTransferDirection(DMA1, LL_DMA_CHANNEL_2, LL_DMA_DIRECTION_PERIPH_TO_MEMORY);

  LL_DMA_SetChannelPriorityLevel(DMA1, LL_DMA_CHANNEL_2, LL_DMA_PRIORITY_HIGH);

  LL_DMA_SetMode(DMA1, LL_DMA_CHANNEL_2, LL_DMA_MODE_CIRCULAR);

  LL_DMA_SetPeriphIncMode(DMA1, LL_DMA_CHANNEL_2, LL_DMA_PERIPH_NOINCREMENT);

  LL_DMA_SetMemoryIncMode(DMA1, LL_DMA_CHANNEL_2, LL_DMA_MEMORY_INCREMENT);

  LL_DMA_SetPeriphSize(DMA1, LL_DMA_CHANNEL_2, LL_DMA_PDATAALIGN_HALFWORD);

  LL_DMA_SetMemorySize(DMA1, LL_DMA_CHANNEL_2, LL_DMA_MDATAALIGN_HALFWORD);

  /* USER CODE BEGIN ADC2_Init 1 */

  /* USER CODE END ADC2_Init 1 */

  /** Common config
  */
  ADC_InitStruct.Resolution = LL_ADC_RESOLUTION_12B;
  ADC_InitStruct.DataAlignment = LL_ADC_DATA_ALIGN_RIGHT;
  ADC_InitStruct.LowPowerMode = LL_ADC_LP_MODE_NONE;
  LL_ADC_Init(ADC2, &ADC_InitStruct);
  ADC_REG_InitStruct.TriggerSource = LL_ADC_REG_TRIG_SOFTWARE;
  ADC_REG_InitStruct.SequencerLength = LL_ADC_REG_SEQ_SCAN_ENABLE_3RANKS;
  ADC_REG_InitStruct.SequencerDiscont = LL_ADC_REG_SEQ_DISCONT_DISABLE;
  ADC_REG_InitStruct.ContinuousMode = LL_ADC_REG_CONV_SINGLE;
  ADC_REG_InitStruct.DMATransfer = LL_ADC_REG_DMA_TRANSFER_UNLIMITED;
  ADC_REG_InitStruct.Overrun = LL_ADC_REG_OVR_DATA_OVERWRITTEN;
  LL_ADC_REG_Init(ADC2, &ADC_REG_InitStruct);
  LL_ADC_SetGainCompensation(ADC2, 0);
  LL_ADC_SetOverSamplingScope(ADC2, LL_ADC_OVS_DISABLE);
  ADC_CommonInitStruct.CommonClock = LL_ADC_CLOCK_ASYNC_DIV2;
  LL_ADC_CommonInit(__LL_ADC_COMMON_INSTANCE(ADC2), &ADC_CommonInitStruct);

  /* Disable ADC deep power down (enabled by default after reset state) */
  LL_ADC_DisableDeepPowerDown(ADC2);
  /* Enable ADC internal voltage regulator */
  LL_ADC_EnableInternalRegulator(ADC2);
  /* Delay for ADC internal voltage regulator stabilization. */
  /* Compute number of CPU cycles to wait for, from delay in us. */
  /* Note: Variable divided by 2 to compensate partially */
  /* CPU processing cycles (depends on compilation optimization). */
  /* Note: If system core clock frequency is below 200kHz, wait time */
  /* is only a few CPU processing cycles. */
  uint32_t wait_loop_index;
  wait_loop_index = ((LL_ADC_DELAY_INTERNAL_REGUL_STAB_US * (SystemCoreClock / (100000 * 2))) / 10);
  while(wait_loop_index != 0)
  {
    wait_loop_index--;
  }

  /** Configure Regular Channel
  */
  LL_ADC_REG_SetSequencerRanks(ADC2, LL_ADC_REG_RANK_1, LL_ADC_CHANNEL_17);
  LL_ADC_SetChannelSamplingTime(ADC2, LL_ADC_CHANNEL_17, LL_ADC_SAMPLINGTIME_12CYCLES_5);
  LL_ADC_SetChannelSingleDiff(ADC2, LL_ADC_CHANNEL_17, LL_ADC_SINGLE_ENDED);

  /** Configure Regular Channel
  */
  LL_ADC_REG_SetSequencerRanks(ADC2, LL_ADC_REG_RANK_2, LL_ADC_CHANNEL_13);
  LL_ADC_SetChannelSamplingTime(ADC2, LL_ADC_CHANNEL_13, LL_ADC_SAMPLINGTIME_24CYCLES_5);
  LL_ADC_SetChannelSingleDiff(ADC2, LL_ADC_CHANNEL_13, LL_ADC_SINGLE_ENDED);

  /** Configure Regular Channel
  */
  LL_ADC_REG_SetSequencerRanks(ADC2, LL_ADC_REG_RANK_3, LL_ADC_CHANNEL_3);
  LL_ADC_SetChannelSamplingTime(ADC2, LL_ADC_CHANNEL_3, LL_ADC_SAMPLINGTIME_12CYCLES_5);
  LL_ADC_SetChannelSingleDiff(ADC2, LL_ADC_CHANNEL_3, LL_ADC_SINGLE_ENDED);
  /* USER CODE BEGIN ADC2_Init 2 */

  /* USER CODE END ADC2_Init 2 */

}


void Error_Handler(void){__disable_irq();lamp_low();dummy_low();while(1){}}
#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file,uint32_t line){(void)file;(void)line;Error_Handler();}
#endif

