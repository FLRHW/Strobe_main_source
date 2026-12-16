/* E03: isolated legacy TIM2 ISR / continuous ADC synchronization test.
 * PA8 dummy output only; PA11 stays GPIO low. No production app invocation. */
#include "main.h"
#include "e03_sync.h"

void SystemClock_Config(void);
static void MX_ADC2_Init(void);
void sync_tim2_irq(void);
enum {S_PENDING=0,S_RUNNING=1,S_PASS=2,S_PLAN=3,S_INIT=4,S_ADC_OVR=5,
      S_DMA=6,S_LATE=7,S_TIMEOUT=8,S_COUNT=9,S_EDGE=10,S_WINDOW=11,
      S_PIN=12,S_RATE=13};
typedef struct {uint32_t chz,us,pulses;} Profile;
static const Profile profiles[]={
    {100u,1000u,3u},{20000u,10u,64u},{20000u,2475u,64u},
    {3560u,333u,32u},{500u,65537u,5u},{5u,800000u,2u}
};
#define NPROFILES (sizeof profiles/sizeof profiles[0])
#define NWIN 8u
#define S_TIMEOUT_TICKS (SYNC_CLOCK/5u)
typedef struct {
    uint32_t rises,falls,period_min,period_max,width_min,width_max;
    uint32_t max_isr_cycles,max_entry_cnt,max_write_bracket;
    uint32_t overrun,phase_clear,phase_ambiguous,scan_count_bad;
    uint32_t phase_bracket_max,phase_bins[10];
} EdgeStats;
typedef struct {
    uint32_t rising,ordinal,t_lo,t_hi,phase_lo,phase_hi,phase_check;
    uint32_t trigger_count,base_scan,phase_clear,complete;
    uint16_t sample[SYNC_WINDOW][3];
} Window;
typedef struct {
    uint32_t status,adc_on,chz,us,pulses,high_arr,low_arr,period_ticks,width_ticks;
    uint32_t scans,measured_hz,max_block_cycles,max_process_cycles,max_trigger_lead;
    uint32_t max_dma_lag,window_count,windows_complete,windows_lost;
    uint32_t min[3],max[3];
    uint64_t sum[3],sumsq[3];
    EdgeStats edges;
} Result;
typedef struct {uint32_t min[3],max[3];uint64_t sum[3],sumsq[3];} Stats;
volatile uint32_t sync_version,sync_done,sync_fatal,sync_index;
volatile Result sync_results[NPROFILES*2u];
volatile Window sync_windows[NPROFILES][NWIN];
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
        if(window_count<NWIN) {
            volatile Window *w=&sync_windows[active_profile][window_count];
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
        LL_TIM_SetAutoReload(TIM2,high_arr);
        plo=TIM3->CNT;lo=DWT->CYCCNT;
        LL_GPIO_SetOutputPin(ST_LED_GPIO_Port,ST_LED_Pin);
        hi=DWT->CYCCNT;phi=TIM3->CNT;count=(uint16_t)TIM4->CNT;check=TIM3->CNT;
        outen=1;
    }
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
#define ACC(c,val) do{uint32_t x=(val);if(x<mn##c)mn##c=x;if(x>mx##c)mx##c=x;sum##c+=x;sq##c+=x*x;dst[c]=(uint16_t)x;}while(0)
static __attribute__((optimize("O2"),noinline))
void process_block(Stats *a,uint32_t off,uint32_t base)
{
    uint32_t mn0=a->min[0],mn1=a->min[1],mn2=a->min[2];
    uint32_t mx0=a->max[0],mx1=a->max[1],mx2=a->max[2];
    uint32_t sum0=0,sum1=0,sum2=0,sq0=0,sq1=0,sq2=0;
    const volatile uint16_t *p=&dma[off];
    for(uint32_t k=0;k<SYNC_HALF;++k,p+=3) {
        uint16_t *dst=mirror[(base+k)&(SYNC_MIRROR-1u)];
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
static void fill_windows(Result *r)
{
    uint32_t n=window_count,f=frontier;
    for(uint32_t i=0;i<n;++i) {
        volatile Window *w=&sync_windows[active_profile][i];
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
    fill_windows(r);
    elapsed=DWT->CYCCNT-start;
    if(elapsed>r->max_block_cycles)r->max_block_cycles=elapsed;
    if(LL_ADC_IsActiveFlag_OVR(ADC2))return S_ADC_OVR;
    if(LL_DMA_IsActiveFlag_TE2(DMA1))return S_DMA;
    if(LL_DMA_IsActiveFlag_HT2(DMA1)||LL_DMA_IsActiveFlag_TC2(DMA1))return S_LATE;
    return S_RUNNING;
}
static int near(uint32_t x,uint32_t y){return x>=y?x-y<=300u:y-x<=300u;}
static Result run(uint32_t id,uint32_t loaded)
{
    Profile pr=profiles[id];
    Result r={.status=S_RUNNING,.adc_on=loaded,.chz=pr.chz,.us=pr.us,.pulses=pr.pulses};
    Stats a={.min={4095u,4095u,4095u}};
    SyncPlan p;
    if(!sync_plan(pr.chz,pr.us,&p)){r.status=S_PLAN;return r;}
    r.high_arr=p.high;r.low_arr=p.low;r.period_ticks=p.period;r.width_ticks=p.width;
    frontier=0;active_profile=id;active_adc=loaded;window_count=0;outen=0;finished=0;
    edge=(EdgeStats){.period_min=UINT32_MAX,.width_min=UINT32_MAX};
    high_arr=p.high;low_arr=p.low;target_pulses=pr.pulses;
    timer_config(&p);
    if(loaded&&!adc_arm()){r.status=S_INIT;goto end;}
    TIM3->CR1=TIM_CR1_CEN;
    uint32_t last=DWT->CYCCNT,first=0,start=last,started=0,tail=0;
    uint32_t timeout=(uint32_t)((uint64_t)p.period*(pr.pulses-1u)+p.width+SYNC_CLOCK);
    while(r.status==S_RUNNING) {
        if(GPIOA->IDR&LAMP_EN_Pin){r.status=S_PIN;break;}
        if(loaded)r.status=block(&r,&a,&last,&first);
        if(r.status!=S_RUNNING)break;
        if(!started && (loaded?frontier>=10240u:(uint32_t)(DWT->CYCCNT-start)>=SYNC_CLOCK/50u)) {
            start=DWT->CYCCNT;started=1;pulse_start();
        }
        if(edge.overrun||edge.scan_count_bad){r.status=S_EDGE;break;}
        if(started && (uint32_t)(DWT->CYCCNT-start)>timeout){r.status=S_TIMEOUT;break;}
        if(finished) {
            if(!loaded){r.status=S_PASS;break;}
            if(!tail)tail=frontier+2u*SYNC_HALF;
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
    r.scans=frontier;r.window_count=window_count;r.edges=edge;
    for(unsigned c=0;c<3u;++c){r.min[c]=a.min[c];r.max[c]=a.max[c];r.sum[c]=a.sum[c];r.sumsq[c]=a.sumsq[c];}
    if(r.status==S_PASS) {
        if(edge.rises!=pr.pulses||edge.falls!=pr.pulses||edge.overrun||
           !near(edge.period_min,p.period)||!near(edge.period_max,p.period)||
           !near(edge.width_min,p.width)||!near(edge.width_max,p.width))r.status=S_EDGE;
        else if(loaded&&(r.window_count!=(pr.pulses*2u<NWIN?pr.pulses*2u:NWIN)||
                  r.windows_complete!=r.window_count||r.windows_lost))r.status=S_WINDOW;
        else if(loaded&&(r.measured_hz<SYNC_RATE-5000u||r.measured_hz>SYNC_RATE+5000u))r.status=S_RATE;
    }
    return r;
}
int main(void)
{
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
    lamp_low();LL_GPIO_SetPinOutputType(LAMP_EN_GPIO_Port,LAMP_EN_Pin,LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(LAMP_EN_GPIO_Port,LAMP_EN_Pin,LL_GPIO_MODE_OUTPUT);
    dummy_low();LL_GPIO_SetPinOutputType(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinSpeed(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_SPEED_FREQ_HIGH);
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_PWR);
    LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SYSCFG);
    LL_PWR_DisableUCPDDeadBattery();SystemClock_Config();
    LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMAMUX1|LL_AHB1_GRP1_PERIPH_DMA1);
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_TIM2|LL_APB1_GRP1_PERIPH_TIM3|LL_APB1_GRP1_PERIPH_TIM4);
    NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
    NVIC_SetPriority(TIM2_IRQn,0);
    CoreDebug->DEMCR|=CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT=0;DWT->CTRL|=DWT_CTRL_CYCCNTENA_Msk;
    sync_version=1;
    uint32_t t=DWT->CYCCNT;
    for(volatile unsigned i=0;i<100u;++i){}
    if(DWT->CYCCNT==t){sync_fatal=S_INIT;goto done;}
    MX_ADC2_Init();LL_mDelay(1);
    LL_ADC_StartCalibration(ADC2,LL_ADC_SINGLE_ENDED);t=DWT->CYCCNT;
    while(LL_ADC_IsCalibrationOnGoing(ADC2))
        if((uint32_t)(DWT->CYCCNT-t)>S_TIMEOUT_TICKS){sync_fatal=S_INIT;goto done;}
    LL_mDelay(1);
    for(uint32_t i=0;i<NPROFILES*2u;++i){
        sync_index=i;sync_results[i]=run(i/2u,i&1u);
        if(sync_results[i].status!=S_PASS){sync_fatal=sync_results[i].status;break;}
        sync_index=i+1u;
    }
done:
    stop_timers();sync_done=1;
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
