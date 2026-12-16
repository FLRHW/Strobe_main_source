/* E02: isolated hardware timing experiment. PA11 is never timer-muxed. */
#include "main.h"
#include "e02_timing.h"

void SystemClock_Config(void);
enum { E02_PENDING=0, E02_RUNNING=1, E02_PASS=2, E02_PLAN=3,
       E02_TIMEOUT=4, E02_OVERCAPTURE=5, E02_ORDER=6, E02_TIMING=7,
       E02_POLL_GAP=8, E02_LAMP=9, E02_DWT=10 };
typedef struct { uint32_t centihz, us, pulses; } Profile;
static const Profile profiles[]={
    {100,1000,3}, {29999,10,300}, {29999,1650,300},
    {10000,333,100}, {1000,50000,12}, {500,65537,6},
    {100,499999,3}, {50,999999,3}, {5,999999,2}
};
#define E02_COUNT (sizeof profiles/sizeof profiles[0])
typedef struct {
    uint32_t status, centihz, us, requested_pulses;
    uint32_t master_period, slave_psc, slave_arr, slave_ccr, predicted_width;
    uint32_t rises, falls, period_min, period_max, width_min, width_max;
    uint32_t max_poll_gap, last_sr, last_pins, max_interval_bound;
    uint32_t gate_valid, gate_bad, gate_min, gate_max, gate_last_raw, gate_last;
} Result;
volatile uint32_t tim_test_version, tim_test_done, tim_test_fatal, tim_test_index;
volatile uint32_t tim_test_request; /* after suite: 1-based profile to repeat */
volatile Result tim_test_results[E02_COUNT];
volatile Result tim_test_repeat_result;

static void lamp_low(void)
{
    LL_GPIO_ResetOutputPin(LAMP_EN_GPIO_Port,LAMP_EN_Pin);
}
static void stop_test(void)
{
    TIM2->CR1=0;
    TIM1->SMCR=0;
    TIM1->CR1=0;
    TIM1->BDTR=0;
    TIM1->CCER=0;
    TIM3->CR1=0;
    TIM3->CCER=0;
    LL_GPIO_ResetOutputPin(ST_LED_GPIO_Port,ST_LED_Pin);
    LL_GPIO_SetPinMode(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_MODE_OUTPUT);
    lamp_low();
}
static void configure(const E02Plan *p)
{
    /* Reset register banks; no application IRQ/DMA enabled. */
    LL_APB2_GRP1_ForceReset(LL_APB2_GRP1_PERIPH_TIM1);
    LL_APB2_GRP1_ReleaseReset(LL_APB2_GRP1_PERIPH_TIM1);
    LL_APB1_GRP1_ForceReset(LL_APB1_GRP1_PERIPH_TIM2 | LL_APB1_GRP1_PERIPH_TIM3);
    LL_APB1_GRP1_ReleaseReset(LL_APB1_GRP1_PERIPH_TIM2 | LL_APB1_GRP1_PERIPH_TIM3);

    /* TIM2: 32-bit master, full timer clock, update drives TIM1 ITR1.
     * UG before selecting trigger and arming the slave. */
    TIM2->CR1=TIM_CR1_ARPE;
    TIM2->PSC=0;
    TIM2->ARR=p->period-1u;
    TIM2->EGR=TIM_EGR_UG;
    TIM2->SR=0;
    TIM2->CNT=p->period-1u;
    TIM2->CR2=LL_TIM_TRGO_UPDATE;

    /* TIM1 PWM2 one-pulse: 1 counter tick of initial low, then width_ticks
     * high; overflow clears CEN and returns output to low. */
    TIM1->CR1=TIM_CR1_OPM | TIM_CR1_ARPE;
    TIM1->PSC=p->div-1u;
    TIM1->ARR=p->width_ticks;
    TIM1->CCR1=1;
    TIM1->CCMR1=LL_TIM_OCMODE_PWM2 | TIM_CCMR1_OC1PE;
    TIM1->RCR=0;
    TIM1->EGR=TIM_EGR_UG;
    TIM1->SR=0;
    TIM1->CR2=LL_TIM_TRGO_OC1REF;
    TIM1->CCER=TIM_CCER_CC1E;
    TIM1->BDTR=TIM_BDTR_MOE;
    /* Route only PA8; PA11 remains GPIO output low. */
    LL_GPIO_SetAFPin_8_15(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_AF_6);
    LL_GPIO_SetPinMode(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_MODE_ALTERNATE);

    /* TIM3 counts only while TIM1 OC1REF (ITR0) is high.
     * Its modulo-65536 delta is read after each physical PA8 fall. */
    TIM3->PSC=0;
    TIM3->ARR=65535u;
    TIM3->EGR=TIM_EGR_UG;
    TIM3->SR=0;
    TIM3->SMCR=LL_TIM_TS_ITR0 | LL_TIM_SLAVEMODE_GATED;
    TIM3->CR1=TIM_CR1_CEN;
    TIM1->SMCR=LL_TIM_TS_ITR1 | LL_TIM_SLAVEMODE_TRIGGER;
}

static void extrema(uint32_t x,uint32_t *lo,uint32_t *hi)
{
    if(x<*lo) *lo=x;
    if(x>*hi) *hi=x;
}
/* PA8 input buffer remains enabled in AF mode (RM0440 GPIO section).
 * TIM3 gated count is a secondary diagnostic, independent of TRC captures.
 * No GPIO write participates in generating a pulse. */
static __attribute__((optimize("O2"))) Result run_profile(Profile pr)
{
    Result r={0};
    E02Plan p;
    r.status=E02_RUNNING;
    r.centihz=pr.centihz; r.us=pr.us; r.requested_pulses=pr.pulses;
    if(!e02_plan(pr.centihz,pr.us,&p)) { r.status=E02_PLAN; return r; }
    r.master_period=p.period;
    r.slave_psc=p.div-1u; r.slave_arr=p.width_ticks; r.slave_ccr=1;
    r.predicted_width=p.width_cycles;
    r.period_min=UINT32_MAX; r.width_min=UINT32_MAX;
    r.gate_min=UINT32_MAX;
    configure(&p);
    uint16_t last_gate=(uint16_t)TIM3->CNT;
    uint32_t initial=GPIOA->IDR;
    uint32_t last_poll=DWT->CYCCNT, last_edge=last_poll;
    uint32_t rise_time=0, rise_gap=0;
    uint32_t high=0;
    if(initial&LAMP_EN_Pin) { r.status=E02_LAMP; stop_test(); return r; }
    if(initial&ST_LED_Pin) { r.status=E02_ORDER; stop_test(); return r; }

    TIM2->CR1 |= TIM_CR1_CEN;
    while(r.falls<pr.pulses) {
        uint32_t pins=GPIOA->IDR;
        uint32_t now=DWT->CYCCNT;
        uint32_t gap=now-last_poll;
        last_poll=now;
        if(gap>r.max_poll_gap) r.max_poll_gap=gap;
        r.last_pins=pins;
        /* A 600-cycle (4 us) ceiling is smaller than half the shortest
         * 10 us pulse: no complete legitimate pulse can hide in a gap. */
        if(gap>600u) { r.status=E02_POLL_GAP; break; }
        if(pins&LAMP_EN_Pin) { r.status=E02_LAMP; break; }
        uint32_t level=(pins&ST_LED_Pin)!=0u;
        if(level!=high) {
            high=level;
            last_edge=now;
            if(level) {
                if(r.rises) {
                    uint32_t dt=now-rise_time;
                    uint32_t bound=e02_poll_bound(gap,rise_gap);
                    extrema(dt,&r.period_min,&r.period_max);
                    if(bound>r.max_interval_bound) r.max_interval_bound=bound;
                    if(!e02_within(dt,p.period,bound)) {
                        ++r.rises; r.status=E02_TIMING; break;
                    }
                }
                rise_time=now; rise_gap=gap; ++r.rises;
            } else {
                uint32_t dt=now-rise_time;
                uint32_t bound=e02_poll_bound(gap,rise_gap);
                extrema(dt,&r.width_min,&r.width_max);
                if(bound>r.max_interval_bound) r.max_interval_bound=bound;
                ++r.falls;
                /* Allow the internal gate to settle, then confirm it is
                 * stopped. Poll-based width supplies wrap disambiguation.
                 * A gate discrepancy is explicitly counted, not silently
                 * substituted for a physical PA8 interval. */
                uint32_t wait=DWT->CYCCNT;
                while((uint32_t)(DWT->CYCCNT-wait)<16u) {}
                uint16_t cap_a=(uint16_t)TIM3->CNT;
                wait=DWT->CYCCNT;
                while((uint32_t)(DWT->CYCCNT-wait)<16u) {}
                uint16_t cap_b=(uint16_t)TIM3->CNT;
                uint16_t raw=(uint16_t)(cap_b-last_gate);
                uint32_t gate=e02_unwrap(raw,dt);
                last_gate=cap_b;
                r.gate_last_raw=raw;
                r.gate_last=gate;
                r.last_sr=TIM3->SR;
                if(cap_a!=cap_b || !e02_within(gate,p.width_cycles,4u)) {
                    ++r.gate_bad;
                } else {
                    ++r.gate_valid;
                    extrema(gate,&r.gate_min,&r.gate_max);
                }
                if(!e02_within(dt,p.width_cycles,bound)) {
                    r.status=E02_TIMING; break;
                }
            }
        }
        if((uint32_t)(now-last_edge)>p.period+E02_CLOCK/2u) {
            r.status=E02_TIMEOUT; break;
        }
    }
    stop_test();
    if(r.status==E02_RUNNING) r.status=E02_PASS;
    return r;
}

int main(void)
{
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
    lamp_low();
    LL_GPIO_SetPinOutputType(LAMP_EN_GPIO_Port,LAMP_EN_Pin,LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(LAMP_EN_GPIO_Port,LAMP_EN_Pin,LL_GPIO_MODE_OUTPUT);
    LL_GPIO_ResetOutputPin(ST_LED_GPIO_Port,ST_LED_Pin);
    LL_GPIO_SetPinOutputType(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinSpeed(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinMode(ST_LED_GPIO_Port,ST_LED_Pin,LL_GPIO_MODE_OUTPUT);
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_PWR);
    LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SYSCFG);
    LL_PWR_DisableUCPDDeadBattery();
    SystemClock_Config();
    LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_TIM1);
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_TIM2|LL_APB1_GRP1_PERIPH_TIM3);
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT=0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    tim_test_version=2;
    uint32_t dwt_start=DWT->CYCCNT;
    for(unsigned i=0;i<32u;++i) __NOP();
    if(DWT->CYCCNT==dwt_start) tim_test_fatal=E02_DWT;
    for(uint32_t i=0;i<E02_COUNT && !tim_test_fatal;++i) {
        tim_test_index=i;
        tim_test_results[i]=run_profile(profiles[i]);
        if(tim_test_results[i].status!=E02_PASS) {
            tim_test_fatal=tim_test_results[i].status;
            break;
        }
        tim_test_index=i+1u;
    }
    tim_test_done=1;
    for(;;) {
        lamp_low();
        uint32_t req=tim_test_request;
        if(req) {
            tim_test_request=0;
            if(!tim_test_fatal && req<=E02_COUNT) {
                tim_test_done=0;
                tim_test_repeat_result=run_profile(profiles[req-1u]);
                if(tim_test_repeat_result.status!=E02_PASS)
                    tim_test_fatal=tim_test_repeat_result.status;
                tim_test_done=1;
            }
        }
    }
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


void Error_Handler(void)
{
    __disable_irq();
    lamp_low();
    for(;;) {}
}
#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
    (void)file; (void)line;
    Error_Handler();
}
#endif
