/* E08: actual TIM2 settings application at dummy-pulse rising boundaries.
 * PA8 dummy only; PA11 remains GPIO low. Supply and lamp control excluded. */
#include "main.h"
#include "e03_sync.h"
#include "e04_load.h"
#pragma GCC push_options
#pragma GCC optimize ("O2")
#include "e07_shadow.h"
#include "strobe_request.h"
#include "e05c_results.h"
#define LINK_RX_N 512u
#include "e05b_dma.h"
#include "e05c_transport.h"
#pragma GCC pop_options

void SystemClock_Config(void);
static void MX_ADC2_Init(void);
void sync_tim2_irq(void);
enum {S_PENDING=0,S_RUNNING=1,S_PASS=2,S_PLAN=3,S_INIT=4,S_ADC_OVR=5,
      S_DMA=6,S_LATE=7,S_TIMEOUT=8,S_COUNT=9,S_EDGE=10,S_WINDOW=11,
      S_PIN=12,S_RATE=13,S_WORK=14,S_UART=15,S_RX=16,S_CAPTURE=17,S_LINK=18};
typedef struct {uint32_t chz,us,pulses,baud,wave_hz,rx_hz,pulse_stream,expect_drop,capture_hz;} Profile;
static const uint32_t expected_capture_pairs[]={0u,4u,6u,6u,3u};
static const Profile profiles[]={
    {20000u,10u,400u,115200u,0u,10u,1u,0u,0u},
    {20000u,10u,400u,1000000u,10000u,100u,1u,0u,2u},
    {20000u,2475u,600u,1000000u,10000u,100u,1u,0u,2u},
    {20000u,2475u,600u,1000000u,20000u,100u,1u,1u,2u},
    {50u,800000u,3u,1000000u,10000u,100u,1u,0u,2u}
};
#define NPROFILES (sizeof profiles/sizeof profiles[0])
#define NWIN E05C_WINDOWS
#define WAVE_QCAP 16u
#define S_TIMEOUT_TICKS (SYNC_CLOCK/5u)
typedef struct {uint32_t boundary,rising;} EdgeEvent;
typedef struct {uint8_t type,kind,n,data[SW_MAX_PAYLOAD];} TxFrame;
typedef struct {uint32_t head,tail,capacity;TxFrame *q;} TxQueue;
static WorkStats work;
static SWRequest shadow;
static volatile E08Timing timing;
static volatile E08Timing load_apply_results[NPROFILES];
static volatile uint32_t pending_plan,staged_high,staged_low,staged_id,applied_id;
static uint32_t required_width,required_period,initial_high,initial_low;
static volatile EdgeEvent edge_queue[E04_EDGE_CAP];
static volatile uint32_t edge_head,edge_tail,edge_peak,edge_overflow;
static TxFrame high_store[E04_QCAP],wave_store[WAVE_QCAP],cap_store[E04_QCAP];
static TxQueue tx_high={0,0,E04_QCAP,high_store},tx_wave={0,0,WAVE_QCAP,wave_store},tx_cap={0,0,E04_QCAP,cap_store};
static uint8_t tx_buffer[SW_MAX_WIRE],wave_p[SW_MAX_PAYLOAD],pulse_p[SW_MAX_PAYLOAD];
static uint32_t wave_n,pulse_n,next_wave,wave_step,transmitting,tx_kind,tx_len;
static uint32_t wave_since,pulse_since;
static volatile uint32_t tx_dma_done,tx_irq_errors,tx_irq_count;
static uint32_t tx_seq,rx_seq,next_tele,next_diag,work_start;
static uint8_t link_expected_marker[80];
static uint32_t link_want,link_got,link_rx_time_base;
static SWParser rx_parser;
static E04Pulse pulse;
static uint32_t pulse_active,pulse_first_scan;
static uint64_t pulse_product_start;
typedef struct {uint32_t state,id,pulse_id,anchor,rising,offset;uint16_t sample[E05_CAP_N][3];} CaptureSlot;
static CaptureSlot cap[2]; /* one reserved pair: rising and falling */
static uint32_t cap_selected,next_cap,cap_next_tx;
volatile uint16_t tele_example[2][E05_CAP_N][3];
volatile uint32_t tele_example_anchor[2];
void load_tx_irq(void);
typedef struct {uint32_t min[3],max[3];uint64_t sum[3],sumsq[3];} Stats;
volatile uint32_t load_test_version,load_test_done,load_test_fatal,load_test_index;
volatile uint32_t load_sync_attempts,load_sync_ok,load_dump_status,load_dump_bytes;
volatile Result load_test_results[NPROFILES];
volatile WorkStats load_work_results[NPROFILES];
volatile Window load_test_windows[NPROFILES][NWIN];
static volatile uint16_t dma[SYNC_WORDS];
static uint16_t mirror[SYNC_MIRROR][3];
static volatile uint32_t frontier,active_adc,active_profile,window_count;
static volatile uint32_t outen,finished,high_arr,low_arr,target_pulses;
static volatile uint32_t rise_stamp;
static volatile EdgeStats edge;
static void lamp_low(void){LL_GPIO_ResetOutputPin(LAMP_EN_GPIO_Port,LAMP_EN_Pin);}
static void dummy_low(void){LL_GPIO_ResetOutputPin(ST_LED_GPIO_Port,ST_LED_Pin);}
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
        if(edge.rises) ext(thi-rise_stamp,&edge.period_min,&edge.period_max);
        rise_stamp=thi;++edge.rises;
    } else {
        ext(thi-rise_stamp,&edge.width_min,&edge.width_max);++edge.falls;
    }
    uint32_t clear=sync_phase_clear(plo,phi,check) && dt<200u;
    uint32_t span=(phi+SYNC_PERIOD-plo)%SYNC_PERIOD;
    if(span>edge.phase_bracket_max)edge.phase_bracket_max=span;
    if(clear){++edge.phase_clear;++edge.phase_bins[plo/30u];}
    else ++edge.phase_ambiguous;
    if(active_adc) {
        uint32_t f=frontier;
        uint32_t n=sync_extend(f,count);
        if(n-f>SYNC_RING+1u || n<3u) {++edge.scan_count_bad;return;}
        uint32_t h=edge_head;
        if(h-edge_tail>=E04_EDGE_CAP){++edge_overflow;return;}
        edge_queue[h&(E04_EDGE_CAP-1u)]=(EdgeEvent){e04_edge_boundary(n,rising),rising};
        __DMB();edge_head=h+1u;
        if(h+1u-edge_tail>edge_peak)edge_peak=h+1u-edge_tail;
        if(window_count<NWIN) {
            volatile Window *w=&load_test_windows[active_profile][window_count];
            w->rising=rising;w->ordinal=edge.rises+edge.falls;
            w->t_lo=tlo;w->t_hi=thi;w->phase_lo=plo;w->phase_hi=phi;w->phase_check=check;
            w->trigger_count=n;w->base_scan=n-3u;w->phase_clear=clear;
            __DMB();++window_count;
        }
    }
}
/* Keep dev2 steady-state branch ordering and ARR arithmetic. Only the pin
 * is substituted. Instrumentation around write is explicit, no live edits. */
void sync_tim2_irq(void)
{
    uint32_t start=DWT->CYCCNT,entry=TIM2->CNT;
    uint32_t rising,lo,hi,plo,phi,check;
    uint16_t count;
    LL_TIM_ClearFlag_UPDATE(TIM2);
    if(outen) {
        rising=0;
        plo=TIM3->CNT;lo=DWT->CYCCNT;
        LL_GPIO_ResetOutputPin(ST_LED_GPIO_Port,ST_LED_Pin);
        hi=DWT->CYCCNT;phi=TIM3->CNT;count=(uint16_t)TIM4->CNT;check=TIM3->CNT;
        outen=0;LL_TIM_SetAutoReload(TIM2,low_arr);
    } else {
        rising=1;
        /* Commit a complete staged tuple only before a new high interval.
         * The previous low interval has already finished. No forced UPDATE. */
        uint32_t commit=pending_plan;
        if(commit){__DMB();high_arr=staged_high;low_arr=staged_low;}
        LL_TIM_SetAutoReload(TIM2,high_arr);
        plo=TIM3->CNT;lo=DWT->CYCCNT;
        LL_GPIO_SetOutputPin(ST_LED_GPIO_Port,ST_LED_Pin);
        hi=DWT->CYCCNT;phi=TIM3->CNT;count=(uint16_t)TIM4->CNT;check=TIM3->CNT;
        outen=1;
        if(commit){++timing.timing_changes;applied_id=staged_id;__DMB();pending_plan=0u;}
    }
    /* Measure every actual edge against the plan which governed that interval.
     * Period across a change belongs to the PREVIOUS rising edge's plan. */
    if(rising){
        if(edge.rises){
            uint32_t d=e08_distance(hi-rise_stamp,required_period);
            ++timing.period_checked;if(d>timing.max_period_error)timing.max_period_error=d;
            if(d>300u)++timing.period_bad;
        }
        required_period=4u*(high_arr+low_arr+2u);
        required_width=4u*(high_arr+1u);
    }else{
        uint32_t d=e08_distance(hi-rise_stamp,required_width);
        ++timing.width_checked;if(d>timing.max_width_error)timing.max_width_error=d;
        if(d>300u)++timing.width_bad;
        if(high_arr==initial_high&&low_arr==initial_low)++timing.base_pulses;
        else ++timing.alternate_pulses;
    }
    if(TIM2->ARR!=(rising?high_arr:low_arr))++timing.arr_bad;
    record_edge(rising,lo,hi,plo,phi,count,check);
    if(entry>edge.max_entry_cnt)edge.max_entry_cnt=entry;
    if(TIM2->SR&TIM_SR_UIF) {
        ++edge.overrun;TIM2->CR1=0;dummy_low();finished=1;
    } else if(!rising && edge.falls>=target_pulses) {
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
void load_tx_irq(void)
{
    if(LL_DMA_IsActiveFlag_TE3(DMA1))++tx_irq_errors;
    if(LL_DMA_IsActiveFlag_TC3(DMA1)){++tx_irq_count;tx_dma_done=1;}
    LL_DMA_ClearFlag_GI3(DMA1);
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
    if(transmitting) {
        if(!tx_dma_done || !LL_USART_IsActiveFlag_TC(USART1))return;
        LL_DMA_DisableChannel(DMA1,LL_DMA_CHANNEL_3);
        ++work.sent[tx_kind];work.tx_bytes+=tx_len;transmitting=0;
    }
    /* A capture pair is bursty; pace at most one 126-byte capture
       frame per 15 ms, smoothing capture bursts within 1 Mbaud capacity. */
    uint32_t now=DWT->CYCCNT;
    TxQueue *q=tx_high.head!=tx_high.tail?&tx_high:
        tx_cap.head!=tx_cap.tail&&(int32_t)(now-cap_next_tx)>=0?&tx_cap:&tx_wave;
    if(q->head==q->tail)return;
    TxFrame *f=&q->q[q->tail&(q->capacity-1u)];
    tx_kind=f->kind;
    /* Sequence and envelope uptime assigned in actual transmission order. */
    tx_len=sw_encode(f->type,(uint16_t)tx_seq++,(now-work_start)/150000u,
                     link_boot(active_profile,0),f->data,tx_buffer);
    if(!tx_len){++tx_irq_errors;return;}
    /* Receiver independently validates CRC, sequence, lengths and ordered digest. */
    work.link_hash=link_hash(work.link_hash,f->type,f->data);
    if(q==&tx_cap)cap_next_tx=now+3u*SYNC_CLOCK/200u;
    ++q->tail;
    tx_dma_done=0;LL_DMA_ClearFlag_GI3(DMA1);LL_USART_ClearFlag_TC(USART1);
    LL_DMA_ConfigAddresses(DMA1,LL_DMA_CHANNEL_3,(uint32_t)tx_buffer,
        (uint32_t)&USART1->TDR,LL_DMA_DIRECTION_MEMORY_TO_PERIPH);
    LL_DMA_SetDataLength(DMA1,LL_DMA_CHANNEL_3,tx_len);
    transmitting=1;LL_DMA_EnableChannel(DMA1,LL_DMA_CHANNEL_3);
}
static __attribute__((optimize("O2"),noinline)) void offer(uint32_t kind,uint8_t type,const uint8_t *p,uint32_t n,uint32_t now)
{
    ++work.offered[kind];
    TxQueue *q=kind==2u?&tx_wave:kind==3u?&tx_cap:&tx_high;
    uint32_t used=q->head-q->tail;
    if(used>=q->capacity) {
        ++work.dropped[kind];if(kind==2u)work.wave_samples_drop+=n;
        return;
    }
    TxFrame *f=&q->q[q->head&(q->capacity-1u)];
    (void)now;
    f->kind=(uint8_t)kind;f->n=(uint8_t)n;f->type=type;
    if(kind&&!e05_payload_valid(type,p)){++work.packet_bad;return;}
    memcpy(f->data,p,sw_len(type));
    ++q->head;++work.queued[kind];
    if(kind==2u){if(used+1u>work.wave_peak)work.wave_peak=used+1u;}
    else if(kind==3u){if(used+1u>work.cap_peak)work.cap_peak=used+1u;}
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
static __attribute__((optimize("O2"))) void pulse_finish(void)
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
    if(!work.pulse_stream)return;
    if(!pulse_n){memset(pulse_p,0,sizeof pulse_p);pulse_since=DWT->CYCCNT;}
    uint8_t *p=pulse_p+4u+E05_PULSE_BYTES*pulse_n;
    e05_pulse_put(p,work.pulses_measured,pulse_first_scan,n,(uint16_t)pulse.ipeak,
        (uint16_t)pulse.bus_first,(uint16_t)pulse.bus_last,(uint16_t)(n?pulse.bus_min:0),
        (uint16_t)pulse.col_peak,work.sum_raw_product-pulse_product_start);
    ++pulse_n;++work.pulse_records;
    if(pulse_n==E05_PULSE_N)pulse_flush(DWT->CYCCNT);
}
/* Admission reserves both slots for a selected pulse. No blocking to
 * wait for UART resources. The one-half lag means complete edge windows
 * are already in mirror, including the post-trigger samples. */
static __attribute__((optimize("O2"))) void capture_add(unsigned slot,uint32_t anchor,uint32_t rising)
{
    CaptureSlot *s=&cap[slot];
    if(!e05_copy_capture(s->sample,mirror,anchor,frontier)){++work.capture_bad;s->state=0;return;}
    s->id=2u*work.capture_pairs-(rising?1u:0u);
    s->pulse_id=work.pulses_measured+1u;s->anchor=anchor;s->rising=rising;
    s->offset=0;s->state=2u;
    ++work.capture_edges;work.capture_samples+=E05_CAP_N;
    if(active_profile==1u&&work.capture_pairs==1u){
        tele_example_anchor[slot]=anchor;
        for(unsigned k=0;k<E05_CAP_N;++k)
            for(unsigned c=0;c<3u;++c)tele_example[slot][k][c]=s->sample[k][c];
    }
}
static __attribute__((optimize("O2"))) void capture_on_edge(EdgeEvent e)
{
    if(!work.capture_hz)return;
    uint32_t anchor=e.rising?e.boundary-1u:e.boundary+2u;
    if(e.rising){
        if(anchor<next_cap)return;
        next_cap=anchor+SYNC_RATE/work.capture_hz;
        ++work.capture_requested;
        if(cap[0].state||cap[1].state){++work.capture_skipped;return;}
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
/* Classify one already copied half, deliberately one half behind frontier,
 * so edge metadata is published before any candidate scan is consumed. */
static __attribute__((optimize("O2"),noinline)) void work_block(uint32_t base)
{
    const uint32_t end=base+SYNC_HALF;
    /* Both the delayed half and its mirror rows are contiguous. New ISR
     * events published while consuming it cannot refer to this old half. */
    _Static_assert(SYNC_HALF<=E04_SPAN_MAX,"span bound");
    _Static_assert(SYNC_MIRROR%SYNC_HALF==0u,"aligned mirror halves");
    for(uint32_t i=base;i<end;) {
        uint32_t stop=end;
        while(edge_tail!=edge_head) {
            __DMB();
            EdgeEvent e=edge_queue[edge_tail&(E04_EDGE_CAP-1u)];
            if(e.boundary>i){
                if(e.boundary<stop)stop=e.boundary;
                break;
            }
            if(e.boundary<i)++work.edge_order_bad;
            capture_on_edge(e);
            if(e.rising) {
                if(pulse_active)++work.edge_order_bad;
                pulse_first_scan=e.boundary;pulse_product_start=work.sum_raw_product;
                pulse=(E04Pulse){.bus_min=4095u};pulse_active=1;
            } else {
                if(!pulse_active)++work.edge_order_bad;
                else pulse_finish();
                pulse_active=0;
            }
            ++edge_tail;
        }
        if(pulse_active)
            e04_accum_span(&pulse,&mirror[i&(SYNC_MIRROR-1u)],stop-i,
                           &work.sum_current,&work.sum_raw_product);
        /* Match E04 ordering: waveform records before the next edge,
         * with the edge itself handled before its boundary sample. */
        if(wave_step){
            if(next_wave<i){++work.edge_order_bad;return;}
            while(next_wave<stop){
                wave_add(next_wave,mirror[next_wave&(SYNC_MIRROR-1u)]);
                next_wave+=wave_step;
            }
        }
        i=stop;
    }
}
/* Publish configured ACK only once the timer ISR has activated the staged
 * plan, or after confirming a metadata-only transaction leaves it unchanged. */
static __attribute__((optimize("O2"))) void apply_service(void){
    if(!shadow.pending || pending_plan || applied_id!=shadow.pending)return;
    E07Tuple t={shadow.original[0],shadow.original[1],shadow.original[2],shadow.original[3]};
    uint32_t tuple[4]={e07_limited(t),t.f,t.v,t.c};
    SyncPlan p;
    if(!sync_plan(t.f,tuple[0],&p)||high_arr!=p.high||low_arr!=p.low){++timing.stage_bad;return;}
    timing.last_high=p.high;timing.last_low=p.low;timing.last_id=shadow.pending;
    timing.applied_mask|=1u<<(shadow.pending-1u);++timing.commits;
    sw_request_configured(&shadow,tuple);
}
static __attribute__((optimize("O2"))) void stage_plan(void){
    E07Tuple t={shadow.original[0],shadow.original[1],shadow.original[2],shadow.original[3]};
    SyncPlan p;
    if(pending_plan||!shadow.pending||shadow.pending>4u||
       !sync_plan(t.f,e07_limited(t),&p)){++timing.stage_bad;return;}
    /* Metadata-only accepted requests need no new timer writes. */
    if(applied_id&&high_arr==p.high&&low_arr==p.low){
        applied_id=shadow.pending;apply_service();return;
    }
    staged_high=p.high;staged_low=p.low;staged_id=shadow.pending;
    __DMB();pending_plan=1u;
}
/* Physical reverse settings fixture, bounded to the agreed test cases. */
static __attribute__((optimize("O2"))) void link_poll(void)
{
    apply_service();
    uint32_t n=link_rx_available();
    if(n>64u)n=64u;
    for(uint32_t i=0;i<n;++i){
        SWFrame f;
        uint8_t st=sw_byte(&rx_parser,link_rx_byte(),(uint16_t)((DWT->CYCCNT-link_rx_time_base)/150000u),&f);
        if(st==SW_NONE)continue;
        if(st!=SW_OK){++work.rx_errors;continue;}
        if(f.boot!=link_boot(active_profile,1)||f.seq!=(uint16_t)rx_seq++){
            ++work.rx_gaps;continue;
        }
        if(f.type==SW_LINK_PROBE){
            if(!work.link_ready||work.link_report||
               !link_probe_valid(f.p,active_profile,work.rx_frames+1u))++work.rx_errors;
            else ++work.rx_frames;
        }else if(f.type==SW_SETTINGS&&active_profile&&work.link_ready&&!work.link_report){
            E07Tuple fixture;uint8_t expected[18];
            uint32_t id=e08_case(active_profile,work.rx_frames+1u,&fixture);
            e07_settings(expected,id,link_boot(active_profile,0),fixture);
            if(memcmp(expected,f.p,sizeof expected)){++work.rx_errors;continue;}
            apply_service();
            uint8_t action=sw_request(&shadow,link_boot(active_profile,0),&f);
            if(action==SR_DROP){++work.rx_errors;continue;}
            if(action==SR_STAGE)stage_plan();
            ++work.rx_frames;
        }else if(f.type==SW_LINK_MARK){
            if(link_got||!link_want||!link_marker_valid(f.p,(uint8_t)link_want,active_profile)||
               memcmp(f.p+8,link_expected_marker+8,64u)){
                ++work.rx_errors;continue;
            }
            work.link_remote_status=f.p[6];work.link_remote_errors=sw_get32(f.p+76);
            work.link_probes=sw_get32(f.p+72);
            link_got=1u;
        }else ++work.rx_errors;
    }
    (void)link_rx_available();
    work.link_rx_peak=link_rx_peak;work.link_dma_bad=link_rx_dma_bad;
    work.link_overruns=link_rx_overruns;work.link_hw_bad=link_rx_hw_bad;work.link_snap_bad=link_rx_snap_bad;
}
static int link_rx_failed(void)
{
    return work.rx_errors||work.rx_gaps||work.link_dma_bad||work.link_overruns||
           work.link_hw_bad||work.link_snap_bad;
}
/* Polled short test markers only while acquisition and queued TX are stopped.
 * Data frames still use the existing DMA path, with independent byte counts. */
static int link_marker_exchange(uint8_t op,uint8_t expect)
{
    uint8_t b[SW_MAX_WIRE];uint32_t t=DWT->CYCCNT;
    link_marker(link_expected_marker,op,active_profile);
    if(op==LINK_END){
        for(unsigned k=0;k<4;++k)sw_put32(link_expected_marker+32u+4u*k,work.sent[k]);
        sw_put32(link_expected_marker+48,work.tx_bytes);sw_put32(link_expected_marker+52,work.pulse_records);
        sw_put32(link_expected_marker+56,work.wave_samples);sw_put32(link_expected_marker+60,work.wave_samples_drop);
        sw_put32(link_expected_marker+64,work.capture_samples);sw_put32(link_expected_marker+68,work.link_hash);
    }
    link_want=expect;link_got=0;
    uint8_t len=sw_encode(SW_LINK_MARK,(uint16_t)tx_seq++,op==LINK_BEGIN?0u:(t-work_start)/150000u,
                         link_boot(active_profile,0),link_expected_marker,b);
    if(!len)return 0;
    LL_USART_ClearFlag_TC(USART1);
    for(unsigned i=0;i<len;++i){
        while(!LL_USART_IsActiveFlag_TXE_TXFNF(USART1)){
            link_poll();if((uint32_t)(DWT->CYCCNT-t)>S_TIMEOUT_TICKS)return 0;
        }
        LL_USART_TransmitData8(USART1,b[i]);
    }
    while(!LL_USART_IsActiveFlag_TC(USART1)){
        link_poll();if((uint32_t)(DWT->CYCCNT-t)>S_TIMEOUT_TICKS)return 0;
    }
    while(!link_got){
        link_poll();
        if(link_rx_failed())return 0;
        if((uint32_t)(DWT->CYCCNT-t)>2u*SYNC_CLOCK){++work.link_ack_timeout;return 0;}
    }
    link_want=0;
    if(work.link_remote_status||work.link_remote_errors||link_rx_failed())return 0;
    if(expect==LINK_READY){if(work.link_probes)return 0;work.link_ready=1u;}
    else {if(work.link_probes!=work.rx_frames)return 0;work.link_report=1u;}
    return 1;
}
static __attribute__((optimize("O2"))) int due(uint32_t now,uint32_t *next,uint32_t delta)
{
    if((int32_t)(now-*next)<0)return 0;
    *next+=delta;
    if((int32_t)(now-*next)>=0){++work.schedule_missed;*next=now+delta;}
    return 1;
}
static __attribute__((optimize("O2"))) void comm_service(void)
{
    uint32_t t=DWT->CYCCNT,now=t;
    apply_service();tx_service();
    if((int32_t)(now-next_tele)>=0 || (int32_t)(now-next_diag)>=0) {
        uint8_t p[SW_MAX_PAYLOAD]={0};
        /* All validity bits clear, synthetic transport-only snapshots. */
        if(due(now,&next_tele,SYNC_CLOCK/20u)){if(active_profile&&shadow.configured_id)sw_request_report(&shadow,p);offer(0u,SW_TELEMETRY,p,0,now);memset(p,0,sizeof p);}
        if(due(now,&next_diag,SYNC_CLOCK))offer(0u,SW_DIAG,p,0,now);
    }
    link_poll();
    /* Avoid holding a slow pulse record until three pulses arrive. */
    if(pulse_n&&(uint32_t)(now-pulse_since)>=SYNC_CLOCK/25u)pulse_flush(now);
    if(wave_n&&(uint32_t)(now-wave_since)>=SYNC_CLOCK/25u)wave_flush(now);
    capture_service();tx_service();
    uint32_t dt=DWT->CYCCNT-t;
    if(dt>work.max_comm_cycles)work.max_comm_cycles=dt;
}
static void work_reset(const Profile *p)
{
    shadow=(SWRequest)SW_REQUEST_INITIAL;
    timing=(E08Timing){0};pending_plan=applied_id=staged_id=staged_high=staged_low=0u;
    required_width=required_period=0u;
    memset(&work,0,sizeof work);work.baud=p->baud;work.wave_hz=p->wave_hz;
    work.rx_hz=p->rx_hz;work.pulse_stream=p->pulse_stream;work.expect_drop=p->expect_drop;work.capture_hz=p->capture_hz;
    work.pulse_samples_min=UINT32_MAX;
    edge_head=edge_tail=edge_peak=edge_overflow=0;
    tx_high.head=tx_high.tail=tx_wave.head=tx_wave.tail=tx_cap.head=tx_cap.tail=0;
    cap[0].state=cap[1].state=cap_selected=next_cap=0;
    pulse_first_scan=0;pulse_product_start=0;
    wave_n=pulse_n=next_wave=transmitting=tx_kind=tx_len=0;
    tx_seq=rx_seq=tx_dma_done=tx_irq_errors=tx_irq_count=pulse_active=0;
    wave_step=e04_wave_step(p->wave_hz);
    rx_parser=(SWParser){0};link_want=link_got=0;link_rx_time_base=DWT->CYCCNT;work.link_hash=LINK_HASH_INIT;
}
static int work_drain(void)
{
    uint32_t t=DWT->CYCCNT;
    work.elapsed_ticks=t-work_start;work.tx_bytes_active=work.tx_bytes;
    wave_flush(t);pulse_flush(t);
    if(cap_selected||cap[0].state==1u||cap[1].state==1u)return 0;
    while(transmitting||tx_high.head!=tx_high.tail||tx_wave.head!=tx_wave.tail||
          tx_cap.head!=tx_cap.tail||cap[0].state==2u||cap[1].state==2u) {
        capture_service();tx_service();link_poll();
        if(link_rx_failed()||tx_irq_errors||(uint32_t)(DWT->CYCCNT-t)>SYNC_CLOCK/2u)return 0;
    }
    work.drain_ticks=DWT->CYCCNT-t;
    return 1;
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
    LL_ADC_REG_StartConversion(ADC2);return 1;
}
static void timer_config(const SyncPlan *p)
{
    NVIC_DisableIRQ(TIM2_IRQn);
    LL_APB1_GRP1_ForceReset(LL_APB1_GRP1_PERIPH_TIM2|LL_APB1_GRP1_PERIPH_TIM3|LL_APB1_GRP1_PERIPH_TIM4);
    LL_APB1_GRP1_ReleaseReset(LL_APB1_GRP1_PERIPH_TIM2|LL_APB1_GRP1_PERIPH_TIM3|LL_APB1_GRP1_PERIPH_TIM4);
    TIM2->PSC=3;TIM2->ARR=p->low;TIM2->EGR=TIM_EGR_UG;TIM2->SR=0;
    /* no ARR preload, same 37.5 MHz timer counter as dev2 */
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
    TIM2->DIER=0;TIM2->CR1=0;TIM2->SR=0;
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
static __attribute__((optimize("O2"))) void fill_windows(Result *r)
{
    uint32_t n=window_count,f=frontier;
    if(r->windows_complete+r->windows_lost==n)return;
    for(uint32_t i=0;i<n;++i) {
        volatile Window *w=&load_test_windows[active_profile][i];
        if(w->complete)continue;
        if(w->base_scan+SYNC_WINDOW>f)continue;
        if(f-w->base_scan>SYNC_MIRROR) {
            w->complete=2;++r->windows_lost;continue;
        }
        for(unsigned k=0;k<SYNC_WINDOW;++k)
            for(unsigned c=0;c<3u;++c)w->sample[k][c]=mirror[(w->base_scan+k)&(SYNC_MIRROR-1u)][c];
        w->complete=1;++r->windows_complete;
    }
}
static uint32_t block(Result *r,Stats *a,uint32_t *last,uint32_t *first)
{
    uint32_t ht=LL_DMA_IsActiveFlag_HT2(DMA1),tc=LL_DMA_IsActiveFlag_TC2(DMA1);
    uint32_t now=DWT->CYCCNT;
    if(LL_ADC_IsActiveFlag_OVR(ADC2))return S_ADC_OVR;
    if(LL_DMA_IsActiveFlag_TE2(DMA1))return S_DMA;
    if(!ht&&!tc) return (uint32_t)(now-*last)>S_TIMEOUT_TICKS?S_TIMEOUT:S_RUNNING;
    if((ht&&tc)||((frontier/SYNC_HALF)&1u?!tc:!ht))return S_LATE;
    if(!validate_count(r))return S_COUNT;
    if(!frontier)*first=now;
    *last=now;
    if(ht)LL_DMA_ClearFlag_HT2(DMA1);else LL_DMA_ClearFlag_TC2(DMA1);
    uint32_t start=DWT->CYCCNT;
    process_block(a,ht?0u:SYNC_HALF*3u,frontier);
    uint32_t elapsed=DWT->CYCCNT-start;
    if(elapsed>r->max_process_cycles)r->max_process_cycles=elapsed;
    __DMB();frontier+=SYNC_HALF;
    uint32_t load_start=DWT->CYCCNT;
    if(frontier>=2u*SYNC_HALF)work_block(frontier-2u*SYNC_HALF);
    uint32_t load_dt=DWT->CYCCNT-load_start;
    if(load_dt>work.max_load_cycles)work.max_load_cycles=load_dt;
    fill_windows(r);
    elapsed=DWT->CYCCNT-start;
    if(elapsed>r->max_block_cycles)r->max_block_cycles=elapsed;
    if(LL_ADC_IsActiveFlag_OVR(ADC2))return S_ADC_OVR;
    if(LL_DMA_IsActiveFlag_TE2(DMA1))return S_DMA;
    if(LL_DMA_IsActiveFlag_HT2(DMA1)||LL_DMA_IsActiveFlag_TC2(DMA1))return S_LATE;
    return S_RUNNING;
}
static Result run(uint32_t id)
{
    Profile pr=profiles[id];uint32_t loaded=1u;
    Result r={.status=S_RUNNING,.adc_on=loaded,.chz=pr.chz,.us=pr.us,.pulses=pr.pulses};
    Stats a={.min={4095u,4095u,4095u}};
    SyncPlan p;
    if(!sync_plan(pr.chz,pr.us,&p)){r.status=S_PLAN;return r;}
    r.high_arr=p.high;r.low_arr=p.low;r.period_ticks=p.period;r.width_ticks=p.width;
    frontier=0;active_profile=id;active_adc=loaded;window_count=0;outen=0;finished=0;
    edge=(EdgeStats){.period_min=UINT32_MAX,.width_min=UINT32_MAX};
    initial_high=high_arr=p.high;initial_low=low_arr=p.low;target_pulses=pr.pulses;
    work_reset(&pr);
    timer_config(&p);
    if(!uart_start(pr.baud)){r.status=S_UART;goto end;}
    work_start=DWT->CYCCNT;
    if(!link_marker_exchange(LINK_BEGIN,LINK_READY)){r.status=S_LINK;goto end;}
    if(loaded&&!adc_arm()){r.status=S_INIT;goto end;}
    work_start=DWT->CYCCNT;cap_next_tx=work_start;
    next_tele=next_diag=work_start;
    TIM3->CR1=TIM_CR1_CEN;
    uint32_t last=DWT->CYCCNT,first=0,start=last,started=0,tail=0;
    uint32_t timeout=(uint32_t)((uint64_t)p.period*(pr.pulses-1u)+p.width+SYNC_CLOCK);
    while(r.status==S_RUNNING) {
        if(GPIOA->IDR&LAMP_EN_Pin){r.status=S_PIN;break;}
        if(loaded)r.status=block(&r,&a,&last,&first);
        if(r.status!=S_RUNNING)break;
        comm_service();
        if(tx_irq_errors||work.packet_bad){r.status=S_UART;break;}
        if(work.capture_bad||work.capture_skipped||work.dropped[3]){r.status=S_CAPTURE;break;}
        if(link_rx_failed()){r.status=S_RX;break;}
        if(edge_overflow||work.edge_order_bad||work.dropped[0]||work.dropped[1]){
            r.status=S_WORK;break;
        }
        if(timing.width_bad||timing.period_bad||timing.arr_bad||timing.stage_bad){r.status=S_EDGE;break;}
        if(!started && (uint32_t)(DWT->CYCCNT-start)>SYNC_CLOCK/5u){r.status=S_TIMEOUT;break;}
        if(!started && (!id||pending_plan) && (loaded?frontier>=10240u:(uint32_t)(DWT->CYCCNT-start)>=SYNC_CLOCK/50u)) {
            start=DWT->CYCCNT;started=1;pulse_start();
        }
        if(edge.overrun||edge.scan_count_bad){r.status=S_EDGE;break;}
        if(started && (uint32_t)(DWT->CYCCNT-start)>timeout){r.status=S_TIMEOUT;break;}
        if(finished) {
            if(!loaded){r.status=S_PASS;break;}
            if(!tail)tail=frontier+3u*SYNC_HALF;
            if(frontier>=tail){r.status=S_PASS;break;}
        }
    }
    if(loaded&&frontier>=2u*SYNC_HALF) {
        uint32_t duration=last-first;
        if(duration)r.measured_hz=(uint32_t)(((uint64_t)(frontier-SYNC_HALF)*SYNC_CLOCK)/duration);
    }
end:
    stop_timers();
    if(loaded && !adc_stop())r.status=S_INIT;
    if(r.status==S_PASS&&!work_drain())r.status=S_UART;
    if(r.status==S_PASS&&!link_marker_exchange(LINK_END,LINK_REPORT))r.status=S_LINK;
    uart_stop();
    work.edge_queue_peak=edge_peak;work.edge_queue_overflow=edge_overflow;
    work.tx_irq_count=tx_irq_count;work.tx_errors=tx_irq_errors;
    work.phase_ambiguous=edge.phase_ambiguous;
    r.scans=frontier;r.window_count=window_count;r.edges=edge;
    for(unsigned c=0;c<3u;++c){r.min[c]=a.min[c];r.max[c]=a.max[c];r.sum[c]=a.sum[c];r.sumsq[c]=a.sumsq[c];}
    if(r.status==S_PASS) {
        if(edge.rises!=pr.pulses||edge.falls!=pr.pulses||edge.overrun||
           !e08_timing_ok((const E08Timing *)&timing,id,pr.pulses)||pending_plan||shadow.pending)r.status=S_EDGE;
        else if(loaded&&(r.window_count!=(pr.pulses*2u<NWIN?pr.pulses*2u:NWIN)||
                  r.windows_complete!=r.window_count||r.windows_lost))r.status=S_WINDOW;
        else if(loaded&&(r.measured_hz<SYNC_RATE-5000u||r.measured_hz>SYNC_RATE+5000u))r.status=S_RATE;
    }
    if(r.status==S_PASS){
        uint32_t expected_wave=wave_step?((frontier-SYNC_HALF-1u)/wave_step+1u):0u;
        if(work.pulses_measured!=pr.pulses||work.pulses_empty||pulse_active||
           edge_head!=edge_tail||work.edge_queue_overflow||work.edge_order_bad||
           work.wave_samples!=expected_wave||work.pulse_records!=(pr.pulse_stream?pr.pulses:0u)||
           work.dropped[0]||work.dropped[1]||
           ((work.dropped[2]!=0u)!=pr.expect_drop)||work.schedule_missed)r.status=S_WORK;
        for(unsigned k=0;k<4u;++k)
            if(work.offered[k]!=work.queued[k]+work.dropped[k]||work.sent[k]!=work.queued[k])r.status=S_UART;
        if(work.tx_errors||work.packet_bad||work.tx_irq_count!=work.sent[0]+work.sent[1]+work.sent[2]+work.sent[3])r.status=S_UART;
        if(work.capture_bad||work.capture_skipped||work.dropped[3]||cap_selected||cap[0].state||cap[1].state||
           work.capture_pairs!=expected_capture_pairs[id]||work.capture_pairs!=work.capture_requested||work.capture_edges!=2u*work.capture_pairs||
           work.capture_samples!=E05_CAP_N*work.capture_edges||work.capture_chunks!=E05_CAP_CHUNKS*work.capture_edges||
           work.sent[3]!=work.capture_chunks||((work.capture_pairs!=0u)!=(pr.capture_hz!=0u)))r.status=S_CAPTURE;
        if(!work.rx_frames||link_rx_failed()||!work.link_ready||!work.link_report||work.link_probes!=work.rx_frames)r.status=S_RX;
    }
    load_work_results[id]=work;load_apply_results[id]=timing;
    return r;
}
/* Startup presence exchange and a fixed-115200 post-test stop-and-wait stream.
 * Independent of timed-profile counters, DMA queue and sequence numbering. */
static int diag_exchange(const uint8_t *p,uint32_t reply,uint32_t off,uint32_t hash,
                         uint32_t limit,uint32_t count_sync){
    uint32_t start=DWT->CYCCNT;
    do{
        SWParser dp={0};
        if(count_sync)++load_sync_attempts;
        uint32_t t=DWT->CYCCNT;
        if(!diag_tx(p,DUMP_FORWARD))return 0;
        while((uint32_t)(DWT->CYCCNT-t)<SYNC_CLOCK/3u){
            uint32_t n=link_rx_available();
            if(link_rx_dma_bad||link_rx_overruns||link_rx_snap_bad)return 0;
            while(n--){
                SWFrame f;
                if(sw_byte(&dp,link_rx_byte(),(uint16_t)((DWT->CYCCNT-t)/150000u),&f)==SW_OK&&
                   dump_simple(&f,DUMP_REVERSE,reply,off,0,hash))return 1;
            }
        }
    }while((uint32_t)(DWT->CYCCNT-start)<limit);
    return 0;
}
static int startup_sync(void){
    uint8_t p[DUMP_PAYLOAD];
    if(!uart_start(115200u))return 0;
    dump_packet(p,D_SYNC,0,0,0);
    int ok=diag_exchange(p,D_SYNC_ACK,0,0,15u*SYNC_CLOCK,1u);
    uart_stop();load_sync_ok=(uint32_t)ok;
    return ok;
}
typedef struct {uint32_t off,n;const volatile uint8_t *p;} DumpSegment;
static uint8_t dump_at(const DumpSegment *s,unsigned n,uint32_t off){
    for(unsigned i=0;i<n;++i)if(off>=s[i].off&&off-s[i].off<s[i].n)return s[i].p[off-s[i].off];
    return 0; /* canonical alignment padding */
}
#define DSEG(field,var) {offsetof(MainDump,field),sizeof(var),(const volatile uint8_t *)&(var)}
static void send_results(void){
    uint32_t meta[6]={load_test_version,load_test_done,load_test_fatal,load_test_index,load_sync_attempts,load_sync_ok};
    const DumpSegment segments[]={
        {0,sizeof meta,(const volatile uint8_t *)meta},
        DSEG(results,load_test_results),DSEG(work,load_work_results),
        DSEG(windows,load_test_windows),DSEG(anchor,tele_example_anchor),DSEG(example,tele_example),DSEG(apply,load_apply_results)
    };
    const unsigned ns=sizeof segments/sizeof segments[0];
    uint32_t hash=LINK_HASH_INIT;uint8_t p[DUMP_PAYLOAD];
    load_dump_status=1;
    for(uint32_t k=0;k<sizeof(MainDump);++k)hash=dump_hash_step(hash,dump_at(segments,ns,k));
    if(!uart_start(115200u))goto fail;
    /* The peer may still be waiting for a failed active profile at 1 Mbaud.
       Retry for longer than its 10 s profile timeout, then send only on ACK. */
    dump_packet(p,D_START,0,sizeof(MainDump),hash);
    if(!diag_exchange(p,D_ACK,0,hash,20u*SYNC_CLOCK,0))goto fail;
    for(uint32_t off=0;off<sizeof(MainDump);){
        uint32_t n=sizeof(MainDump)-off;if(n>DUMP_CHUNK)n=DUMP_CHUNK;
        dump_packet(p,D_DATA,off,n,hash);
        for(uint32_t k=0;k<n;++k)p[20+k]=dump_at(segments,ns,off+k);
        if(!diag_exchange(p,D_ACK,off+n,hash,2u*SYNC_CLOCK,0))goto fail;
        off+=n;load_dump_bytes=off;
    }
    dump_packet(p,D_END,sizeof(MainDump),0,hash);
    if(!diag_exchange(p,D_DONE,sizeof(MainDump),hash,2u*SYNC_CLOCK,0))goto fail;
    uart_stop();load_dump_status=2;return;
fail:
    uart_stop();load_dump_status=3;
}
#undef DSEG

int main(void)
{
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
    lamp_low();LL_GPIO_SetPinOutputType(LAMP_EN_GPIO_Port,LAMP_EN_Pin,LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(LAMP_EN_GPIO_Port,LAMP_EN_Pin,LL_GPIO_MODE_OUTPUT);
    dummy_low();LL_GPIO_SetPinOutputType(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinSpeed(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_SPEED_FREQ_HIGH);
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
    NVIC_SetPriority(DMA1_Channel3_IRQn,2);
    NVIC_SetPriority(DMA1_Channel4_IRQn,1);
    CoreDebug->DEMCR|=CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT=0;DWT->CTRL|=DWT_CTRL_CYCCNTENA_Msk;
    load_test_version=E08_MAIN_VERSION;
    uint32_t t=DWT->CYCCNT;
    for(volatile unsigned i=0;i<100u;++i){}
    if(DWT->CYCCNT==t){load_test_fatal=S_INIT;goto done;}
    MX_ADC2_Init();LL_mDelay(1);
    LL_ADC_StartCalibration(ADC2,LL_ADC_SINGLE_ENDED);t=DWT->CYCCNT;
    while(LL_ADC_IsCalibrationOnGoing(ADC2))
        if((uint32_t)(DWT->CYCCNT-t)>S_TIMEOUT_TICKS){load_test_fatal=S_INIT;goto done;}
    LL_mDelay(1);
    if(!startup_sync()){load_test_fatal=S_LINK;goto done;}
    for(uint32_t i=0;i<NPROFILES;++i){
        load_test_index=i;load_test_results[i]=run(i);
        if(load_test_results[i].status!=S_PASS){load_test_fatal=load_test_results[i].status;break;}
        load_test_index=i+1u;
        LL_mDelay(150); /* receiver has finished ACK and changed baud */
    }
done:
    stop_timers();uart_stop();load_test_done=1;
    send_results();
    while(1){lamp_low();dummy_low();}
}

void SystemClock_Config(void)
{
  LL_FLASH_SetLatency(LL_FLASH_LATENCY_4);
  while(LL_FLASH_GetLatency() != LL_FLASH_LATENCY_4)
  {
  }
  LL_PWR_SetRegulVoltageScaling(LL_PWR_REGU_VOLTAGE_SCALE1);
  LL_RCC_HSE_Enable();
   /* Wait till HSE is ready */
  while(LL_RCC_HSE_IsReady() != 1)
  {
  }

  LL_RCC_PLL_ConfigDomain_SYS(LL_RCC_PLLSOURCE_HSE, LL_RCC_PLLM_DIV_5, 75, LL_RCC_PLLR_DIV_2);
  LL_RCC_PLL_ConfigDomain_ADC(LL_RCC_PLLSOURCE_HSE, LL_RCC_PLLM_DIV_5, 75, LL_RCC_PLLP_DIV_3);
  LL_RCC_PLL_EnableDomain_SYS();
  LL_RCC_PLL_EnableDomain_ADC();
  LL_RCC_PLL_Enable();
   /* Wait till PLL is ready */
  while(LL_RCC_PLL_IsReady() != 1)
  {
  }

  LL_RCC_SetSysClkSource(LL_RCC_SYS_CLKSOURCE_PLL);
  LL_RCC_SetAHBPrescaler(LL_RCC_SYSCLK_DIV_2);
   /* Wait till System clock is ready */
  while(LL_RCC_GetSysClkSource() != LL_RCC_SYS_CLKSOURCE_STATUS_PLL)
  {
  }

  /* Insure 1us transition state at intermediate medium speed clock*/
  for (__IO uint32_t i = (170 >> 1); i !=0; i--);

  /* Set AHB prescaler*/
  LL_RCC_SetAHBPrescaler(LL_RCC_SYSCLK_DIV_1);
  LL_RCC_SetAPB1Prescaler(LL_RCC_APB1_DIV_1);
  LL_RCC_SetAPB2Prescaler(LL_RCC_APB2_DIV_1);

  LL_Init1msTick(150000000);

  LL_SetSystemCoreClock(150000000);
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
