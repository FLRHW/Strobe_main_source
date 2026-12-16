/* E02: isolated hardware timing experiment. PA11 is never timer-muxed. */
#include "main.h"
#include "e02_timing.h"

void SystemClock_Config(void);
enum { E02_PENDING=0, E02_RUNNING=1, E02_PASS=2, E02_PLAN=3,
       E02_TIMEOUT=4, E02_OVERCAPTURE=5, E02_ORDER=6, E02_TIMING=7,
       E02_POLL_GAP=8, E02_LAMP=9 };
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
    uint32_t max_poll_gap, last_sr;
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

    /* TIM3 free-running internal edge capture. Both channels use TRC,
     * sourced from TIM1 OC1REF on ITR0; CH1 rising, CH2 falling. */
    TIM3->PSC=0;
    TIM3->ARR=65535u;
    TIM3->EGR=TIM_EGR_UG;
    TIM3->SR=0;
    TIM3->SMCR=LL_TIM_TS_ITR0;
    TIM3->CCMR1=TIM_CCMR1_CC1S | TIM_CCMR1_CC2S;
    TIM3->CCER=TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC2P;
    TIM3->CR1=TIM_CR1_CEN;
    TIM1->SMCR=LL_TIM_TS_ITR1 | LL_TIM_SLAVEMODE_TRIGGER;
}

static int near(uint32_t x,uint32_t y)
{
    return x>=y ? x-y<=4u : y-x<=4u;
}
static void extrema(uint32_t x,uint32_t *lo,uint32_t *hi)
{
    if(x<*lo) *lo=x;
    if(x>*hi) *hi=x;
}
static Result run_profile(Profile pr)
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
    configure(&p);
    uint32_t last_poll=DWT->CYCCNT, last_edge=last_poll;
    uint32_t rise_time=0;
    uint16_t rise_cap=0;
    TIM2->CR1 |= TIM_CR1_CEN;
    while(r.falls<pr.pulses) {
        uint32_t sr=TIM3->SR;
        uint32_t now=DWT->CYCCNT;
        uint32_t gap=now-last_poll;
        last_poll=now;
        if(gap>r.max_poll_gap) r.max_poll_gap=gap;
        r.last_sr=sr;
        /* Bound the DWT coarse timestamp error to well below half a
         * TIM3 wrap; debugger pauses are not valid measurements. */
        if(gap>10000u) { r.status=E02_POLL_GAP; break; }
        if(LL_GPIO_IsInputPinSet(LAMP_EN_GPIO_Port,LAMP_EN_Pin)) {
            r.status=E02_LAMP; break;
        }
        if(sr&(TIM_SR_CC1OF|TIM_SR_CC2OF)) { r.status=E02_OVERCAPTURE; break; }
        if(sr&TIM_SR_CC1IF) {
            uint16_t cap=(uint16_t)TIM3->CCR1; /* read clears CC1IF */
            if(r.rises!=r.falls) { r.status=E02_ORDER; break; }
            if(r.rises) {
                uint32_t dt=e02_unwrap((uint16_t)(cap-rise_cap),now-rise_time);
                extrema(dt,&r.period_min,&r.period_max);
                if(!near(dt,p.period)) { r.status=E02_TIMING; break; }
            }
            rise_cap=cap; rise_time=now; last_edge=now; ++r.rises;
        }
        if(sr&TIM_SR_CC2IF) {
            uint16_t cap=(uint16_t)TIM3->CCR2;
            if(r.rises!=r.falls+1u) { r.status=E02_ORDER; break; }
            uint32_t dt=e02_unwrap((uint16_t)(cap-rise_cap),now-rise_time);
            extrema(dt,&r.width_min,&r.width_max);
            ++r.falls; last_edge=now;
            if(!near(dt,p.width_cycles)) { r.status=E02_TIMING; break; }
        }
        if((uint32_t)(now-last_edge)>p.period+E02_CLOCK/2u) {
            r.status=E02_TIMEOUT; break;
        }
    }
    /* After the final falling edge the next master edge is at least
     * half a period away. Stop master first, then disable slave/output. */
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
    tim_test_version=1;
    for(uint32_t i=0;i<E02_COUNT;++i) {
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
