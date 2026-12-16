/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "strobe.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_DMA_Init(void);
static void MX_ADC2_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_TIM2_Init(void);
static void MX_TIM6_Init(void);
static void MX_USART2_UART_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* E01 standalone acquisition experiment. No lamp-drive or wire application. */
#define AT_CLOCK 150000000u
#define AT_HALF_SCANS 256u
#define AT_HALF_WORDS (AT_HALF_SCANS * 3u)
#define AT_BLOCKS 4096u
/* 4096 * 256 * 4095 fits in uint32_t. */
_Static_assert((uint64_t)AT_BLOCKS * AT_HALF_SCANS * 4095u <= UINT32_MAX, "statistics sum overflow");
_Static_assert(AT_HALF_SCANS % 4u == 0u, "bus decimation requires complete groups");
#define AT_TIMEOUT (AT_CLOCK / 5u)
enum { AT_PENDING=0, AT_RUNNING=1, AT_PASS=2, AT_OVR=3, AT_DMA=4,
       AT_LATE=5, AT_TIMEOUT_ERR=6, AT_RATE=7, AT_INIT=8 };
typedef struct {
    uint32_t rate, smp, sample_cycles_x2, stats;
} at_profile_t;
/* stats: 0 DMA only, 1 reference O0, 2 reference O2,
   3 unrolled O2, 4 unrolled O2 with bus every fourth scan. */
static const at_profile_t at_profiles[] = {
    {500000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,0u},
    {500000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,1u},
    {500000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,2u},
    {500000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,3u},
    {500000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,4u},
    {600000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,0u},
    {600000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,1u},
    {600000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,2u},
    {600000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,3u},
    {600000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,4u},
    {625000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,0u},
    {625000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,3u},
    {625000u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,4u},
    {652173u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,0u},
    {652173u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,3u},
    {652173u, LL_ADC_SAMPLINGTIME_12CYCLES_5,25u,4u},
};
#define AT_COUNT (sizeof(at_profiles)/sizeof(at_profiles[0]))
typedef struct {
    uint32_t status, rate_hz, sample_cycles_x2, stats;
    uint32_t blocks, scans, measured_hz, max_process_cycles, max_interval_cycles;
    uint32_t min[3], max[3], sum[3];
    uint32_t bus_samples;
} at_result_t;
/* Read via debugger ONLY after adc_test_done becomes nonzero. */
volatile at_result_t adc_test_results[AT_COUNT];
volatile uint32_t adc_test_done, adc_test_index, adc_test_fatal;
volatile uint32_t adc_test_version=2u, adc_test_selfcheck;
static volatile uint16_t at_dma[2u * AT_HALF_WORDS];

static uint32_t at_stop(void)
{
    LL_TIM_DisableCounter(TIM2);
    if (LL_ADC_REG_IsConversionOngoing(ADC2)) {
        LL_ADC_REG_StopConversion(ADC2);
        uint32_t t = DWT->CYCCNT;
        while (LL_ADC_REG_IsConversionOngoing(ADC2))
            if ((uint32_t)(DWT->CYCCNT-t) > AT_TIMEOUT) return 0u;
    }
    LL_DMA_DisableChannel(DMA1, LL_DMA_CHANNEL_2);
    if (LL_ADC_IsEnabled(ADC2)) {
        LL_ADC_Disable(ADC2);
        uint32_t t = DWT->CYCCNT;
        while (LL_ADC_IsEnabled(ADC2))
            if ((uint32_t)(DWT->CYCCNT-t) > AT_TIMEOUT) return 0u;
    }
    LL_DMA_ClearFlag_GI2(DMA1);
    return 1u;
}

static uint32_t at_start(const at_profile_t *p)
{
    LL_ADC_SetChannelSamplingTime(ADC2, LL_ADC_CHANNEL_17, p->smp);
    LL_ADC_SetChannelSamplingTime(ADC2, LL_ADC_CHANNEL_13, p->smp);
    LL_ADC_SetChannelSamplingTime(ADC2, LL_ADC_CHANNEL_3, p->smp);
    LL_ADC_REG_SetTriggerSource(ADC2, LL_ADC_REG_TRIG_EXT_TIM2_TRGO);
    LL_ADC_REG_SetTriggerEdge(ADC2, LL_ADC_REG_TRIG_EXT_RISING);
    LL_DMA_ClearFlag_GI2(DMA1);
    LL_DMA_ConfigAddresses(DMA1, LL_DMA_CHANNEL_2,
        LL_ADC_DMA_GetRegAddr(ADC2, LL_ADC_DMA_REG_REGULAR_DATA),
        (uint32_t)at_dma, LL_DMA_DIRECTION_PERIPH_TO_MEMORY);
    LL_DMA_SetDataLength(DMA1, LL_DMA_CHANNEL_2, 2u * AT_HALF_WORDS);
    LL_DMA_EnableChannel(DMA1, LL_DMA_CHANNEL_2);
    LL_ADC_ClearFlag_ADRDY(ADC2);
    LL_ADC_ClearFlag_OVR(ADC2);
    LL_ADC_ClearFlag_EOS(ADC2);
    LL_ADC_Enable(ADC2);
    uint32_t t = DWT->CYCCNT;
    while (!LL_ADC_IsActiveFlag_ADRDY(ADC2))
        if ((uint32_t)(DWT->CYCCNT-t) > AT_TIMEOUT) return 0u;
    /* Update event loads PSC/ARR while TRGO is disconnected from update.
       ADC is armed only after this event. */
    LL_TIM_SetTriggerOutput(TIM2, LL_TIM_TRGO_RESET);
    LL_TIM_SetPrescaler(TIM2, 0u);
    LL_TIM_SetAutoReload(TIM2, AT_CLOCK / p->rate - 1u);
    LL_TIM_GenerateEvent_UPDATE(TIM2);
    LL_TIM_ClearFlag_UPDATE(TIM2);
    LL_TIM_SetCounter(TIM2, 0u);
    LL_TIM_SetTriggerOutput(TIM2, LL_TIM_TRGO_UPDATE);
    LL_ADC_REG_StartConversion(ADC2);
    LL_TIM_EnableCounter(TIM2);
    return 1u;
}


/* Function-local optimization keeps CubeIDE Debug and CI flags unchanged.
   noinline prevents the caller's optimization level from changing the comparison. */
__attribute__((noinline,optimize("O0")))
static void at_ref_o0(at_result_t *r,uint32_t off)
{
    for (uint32_t k=0;k<AT_HALF_WORDS;k+=3u) {
        for (unsigned c=0;c<3;c++) {
            uint32_t x=at_dma[off+k+c];
            if (x<r->min[c]) r->min[c]=x;
            if (x>r->max[c]) r->max[c]=x;
            r->sum[c]+=x;
        }
    }
}
__attribute__((noinline,optimize("O2")))
static void at_ref_o2(at_result_t *r,uint32_t off)
{
    for (uint32_t k=0;k<AT_HALF_WORDS;k+=3u) {
        for (unsigned c=0;c<3;c++) {
            uint32_t x=at_dma[off+k+c];
            if (x<r->min[c]) r->min[c]=x;
            if (x>r->max[c]) r->max[c]=x;
            r->sum[c]+=x;
        }
    }
}
#define AT_ACC(c,expr) do { uint32_t x=(expr); \
    if (x<lo##c) {lo##c=x;} if (x>hi##c) {hi##c=x;} sum##c+=x; } while (0)
__attribute__((noinline,optimize("O2")))
static void at_unroll(at_result_t *r,uint32_t off)
{
    uint32_t lo0=r->min[0],lo1=r->min[1],lo2=r->min[2];
    uint32_t hi0=r->max[0],hi1=r->max[1],hi2=r->max[2];
    uint32_t sum0=r->sum[0],sum1=r->sum[1],sum2=r->sum[2];
    const volatile uint16_t *p=&at_dma[off];
    for (uint32_t k=0;k<AT_HALF_SCANS;k+=1u) {
        AT_ACC(0,p[0]);
        AT_ACC(1,p[1]);
        AT_ACC(2,p[2]);

        p+=3u;
    }
    r->min[0]=lo0;r->min[1]=lo1;r->min[2]=lo2;
    r->max[0]=hi0;r->max[1]=hi1;r->max[2]=hi2;
    r->sum[0]=sum0;r->sum[1]=sum1;r->sum[2]=sum2;
}
__attribute__((noinline,optimize("O2")))
static void at_bus4(at_result_t *r,uint32_t off)
{
    uint32_t lo0=r->min[0],lo1=r->min[1],lo2=r->min[2];
    uint32_t hi0=r->max[0],hi1=r->max[1],hi2=r->max[2];
    uint32_t sum0=r->sum[0],sum1=r->sum[1],sum2=r->sum[2];
    const volatile uint16_t *p=&at_dma[off];
    for (uint32_t k=0;k<AT_HALF_SCANS;k+=4u) {
        AT_ACC(0,p[0]);
        AT_ACC(1,p[1]);
        AT_ACC(2,p[2]);
        AT_ACC(1,p[4]); AT_ACC(2,p[5]);
        AT_ACC(1,p[7]); AT_ACC(2,p[8]);
        AT_ACC(1,p[10]); AT_ACC(2,p[11]);
        p+=12u;
    }
    r->min[0]=lo0;r->min[1]=lo1;r->min[2]=lo2;
    r->max[0]=hi0;r->max[1]=hi1;r->max[2]=hi2;
    r->sum[0]=sum0;r->sum[1]=sum1;r->sum[2]=sum2;
}
#undef AT_ACC

static void at_process(at_result_t *r,uint32_t off,uint32_t mode)
{
    switch (mode) {
    case 1: at_ref_o0(r,off); break;
    case 2: at_ref_o2(r,off); break;
    case 3: at_unroll(r,off); break;
    case 4: at_bus4(r,off); break;
    default: break;
    }
}

/* Deterministic nonzero software vectors, both DMA halves, accumulated
   across two blocks. DMA is disabled during this check. */
static uint32_t at_selfcheck(void)
{
    at_result_t full={0},thin={0},got[4]={{0}};
    for (unsigned c=0;c<3;c++) {
        full.min[c]=thin.min[c]=4095u;
        for (unsigned m=0;m<4;m++) got[m].min[c]=4095u;
    }
    for (uint32_t k=0;k<2u*AT_HALF_SCANS;k++) {
        for (unsigned c=0;c<3;c++) {
            uint32_t x=(k*(37u+19u*c)+123u*c+17u)&4095u;
            if (k==c) x=4095u;
            if (k==AT_HALF_SCANS+c) x=0u;
            at_dma[3u*k+c]=(uint16_t)x;
            if (x<full.min[c]) full.min[c]=x;
            if (x>full.max[c]) full.max[c]=x;
            full.sum[c]+=x;
            if (c!=0u || k%4u==0u) {
                if (x<thin.min[c]) thin.min[c]=x;
                if (x>thin.max[c]) thin.max[c]=x;
                thin.sum[c]+=x;
            }
        }
    }
    for (unsigned m=0;m<4;m++) {
        at_process(&got[m],0u,m+1u);
        at_process(&got[m],AT_HALF_WORDS,m+1u);
        const at_result_t *expected=(m==3u)?&thin:&full;
        for (unsigned c=0;c<3;c++) {
            if (got[m].min[c]!=expected->min[c] ||
                got[m].max[c]!=expected->max[c] ||
                got[m].sum[c]!=expected->sum[c]) return 0u;
        }
    }
    return 1u;
}

static uint32_t at_case(uint32_t index)
{
    const at_profile_t *p=&at_profiles[index];
    at_result_t r={0};
    r.rate_hz=p->rate;
    r.sample_cycles_x2=p->sample_cycles_x2;
    r.stats=p->stats;
    for (unsigned c=0;c<3;c++) r.min[c]=4095u;
    r.status=AT_RUNNING;
    adc_test_results[index]=r;
    if (!at_start(p)) {
        r.status=AT_INIT;
        goto finish;
    }
    uint32_t first=0u, last=DWT->CYCCNT, previous=last;
    while (r.blocks < AT_BLOCKS) {
        uint32_t ht=LL_DMA_IsActiveFlag_HT2(DMA1);
        uint32_t tc=LL_DMA_IsActiveFlag_TC2(DMA1);
        uint32_t now=DWT->CYCCNT;
        if (LL_ADC_IsActiveFlag_OVR(ADC2)) {r.status=AT_OVR;break;}
        if (LL_DMA_IsActiveFlag_TE2(DMA1)) {r.status=AT_DMA;break;}
        if (!ht && !tc) {
            if ((uint32_t)(now-last)>AT_TIMEOUT) {r.status=AT_TIMEOUT_ERR;break;}
            continue;
        }
        if ((ht && tc) || ((r.blocks & 1u) ? !tc : !ht)) {
            r.status=AT_LATE;break;
        }
        if (!r.blocks) first=now;
        else {
            uint32_t dt=now-previous;
            if (dt>r.max_interval_cycles) r.max_interval_cycles=dt;
        }
        previous=last=now;
        if (ht) LL_DMA_ClearFlag_HT2(DMA1); else LL_DMA_ClearFlag_TC2(DMA1);
        uint32_t off=ht ? 0u : AT_HALF_WORDS;
        uint32_t begin=DWT->CYCCNT;
        at_process(&r,off,p->stats);
        uint32_t elapsed=DWT->CYCCNT-begin;
        if (elapsed>r.max_process_cycles) r.max_process_cycles=elapsed;
        /* Conservative: reject a block if next boundary occurred while
           reading it, since DMA may have started overwriting that half. */
        if (LL_ADC_IsActiveFlag_OVR(ADC2)) {r.status=AT_OVR;break;}
        if (LL_DMA_IsActiveFlag_TE2(DMA1)) {r.status=AT_DMA;break;}
        if (LL_DMA_IsActiveFlag_HT2(DMA1)||LL_DMA_IsActiveFlag_TC2(DMA1)) {
            r.status=AT_LATE;break;
        }
        ++r.blocks;
    }
    r.scans=r.blocks*AT_HALF_SCANS;
    r.bus_samples=p->stats ? r.scans/(p->stats==4u?4u:1u) : 0u;
    if (r.blocks==AT_BLOCKS) {
        uint32_t ticks=last-first;
        if (ticks) r.measured_hz=(uint32_t)(((uint64_t)(AT_BLOCKS-1u)*
                                  AT_HALF_SCANS*AT_CLOCK)/ticks);
        uint32_t error=(r.measured_hz>p->rate)?r.measured_hz-p->rate:p->rate-r.measured_hz;
        r.status=(error<=p->rate/100u)?AT_PASS:AT_RATE;
    }
finish:
    /* Reject partial statistics if a failure occurred. */
    if (!p->stats || r.status!=AT_PASS) {
        for (unsigned c=0;c<3;c++) r.min[c]=r.max[c]=r.sum[c]=0u;
        r.bus_samples=0u;
    }
    uint32_t stopped=at_stop();
    if (!stopped) r.status=AT_INIT;
    adc_test_results[index]=r;
    return stopped;
}

static void adc_test_run(void)
{
    /* PA11 remains a low GPIO. No timer output mux, no application init. */
    LL_GPIO_ResetOutputPin(LAMP_EN_GPIO_Port,LAMP_EN_Pin);
    LL_TIM_DisableIT_UPDATE(TIM2);
    LL_TIM_DisableIT_UPDATE(TIM6);
    LL_DMA_DisableIT_TC(DMA1,LL_DMA_CHANNEL_2);
    LL_DMA_DisableIT_HT(DMA1,LL_DMA_CHANNEL_2);
    LL_DMA_DisableIT_TE(DMA1,LL_DMA_CHANNEL_2);
    NVIC_DisableIRQ(TIM2_IRQn);
    NVIC_DisableIRQ(TIM6_DAC_IRQn);
    NVIC_DisableIRQ(DMA1_Channel2_IRQn);
    LL_DMA_SetChannelPriorityLevel(DMA1, LL_DMA_CHANNEL_2, LL_DMA_PRIORITY_HIGH);
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT=0u;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    uint32_t t=DWT->CYCCNT;
    for (volatile unsigned i=0;i<100u;i++) {}
    if (DWT->CYCCNT==t) {adc_test_fatal=1u;adc_test_done=1u;return;}
    LL_mDelay(1);
    LL_ADC_StartCalibration(ADC2,LL_ADC_SINGLE_ENDED);
    t=DWT->CYCCNT;
    while (LL_ADC_IsCalibrationOnGoing(ADC2)) {
        if ((uint32_t)(DWT->CYCCNT-t)>AT_TIMEOUT) {
            adc_test_fatal=2u;adc_test_done=1u;return;
        }
    }
    LL_mDelay(1);
    adc_test_selfcheck=at_selfcheck()?1u:2u;
    if (adc_test_selfcheck!=1u) {adc_test_fatal=4u;adc_test_done=1u;return;}
    for (adc_test_index=0u;adc_test_index<AT_COUNT;adc_test_index++) {
        if (!at_case(adc_test_index)) {adc_test_fatal=3u;break;}
    }
    __DMB();
    adc_test_done=1u;
}


/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SYSCFG);
  LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_PWR);

  /* System interrupt init*/
  NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);

  /* SysTick_IRQn interrupt configuration */
  NVIC_SetPriority(SysTick_IRQn, NVIC_EncodePriority(NVIC_GetPriorityGrouping(),15, 0));

  /** Disable the internal Pull-Up in Dead Battery pins of UCPD peripheral
  */
  LL_PWR_DisableUCPDDeadBattery();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_ADC2_Init();
  MX_USART1_UART_Init();
  MX_TIM2_Init();
  MX_TIM6_Init();
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */
  adc_test_run();


  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
	LL_GPIO_ResetOutputPin(LAMP_EN_GPIO_Port, LAMP_EN_Pin);
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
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

/**
  * @brief ADC2 Initialization Function
  * @param None
  * @retval None
  */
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

  LL_DMA_SetChannelPriorityLevel(DMA1, LL_DMA_CHANNEL_2, LL_DMA_PRIORITY_LOW);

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
  LL_ADC_SetChannelSamplingTime(ADC2, LL_ADC_CHANNEL_13, LL_ADC_SAMPLINGTIME_12CYCLES_5);
  LL_ADC_SetChannelSingleDiff(ADC2, LL_ADC_CHANNEL_13, LL_ADC_SINGLE_ENDED);

  /** Configure Regular Channel
  */
  LL_ADC_REG_SetSequencerRanks(ADC2, LL_ADC_REG_RANK_3, LL_ADC_CHANNEL_3);
  LL_ADC_SetChannelSamplingTime(ADC2, LL_ADC_CHANNEL_3, LL_ADC_SAMPLINGTIME_12CYCLES_5);
  LL_ADC_SetChannelSingleDiff(ADC2, LL_ADC_CHANNEL_3, LL_ADC_SINGLE_ENDED);
  /* USER CODE BEGIN ADC2_Init 2 */

  /* USER CODE END ADC2_Init 2 */

}

/**
  * @brief TIM2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM2_Init(void)
{

  /* USER CODE BEGIN TIM2_Init 0 */

  /* USER CODE END TIM2_Init 0 */

  LL_TIM_InitTypeDef TIM_InitStruct = {0};

  /* Peripheral clock enable */
  LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_TIM2);

  /* TIM2 interrupt Init */
  NVIC_SetPriority(TIM2_IRQn, NVIC_EncodePriority(NVIC_GetPriorityGrouping(),0, 0));
  NVIC_EnableIRQ(TIM2_IRQn);

  /* USER CODE BEGIN TIM2_Init 1 */

  /* USER CODE END TIM2_Init 1 */
  TIM_InitStruct.Prescaler = 3;
  TIM_InitStruct.CounterMode = LL_TIM_COUNTERMODE_UP;
  TIM_InitStruct.Autoreload = 37499625;
  TIM_InitStruct.ClockDivision = LL_TIM_CLOCKDIVISION_DIV1;
  LL_TIM_Init(TIM2, &TIM_InitStruct);
  LL_TIM_DisableARRPreload(TIM2);
  LL_TIM_SetClockSource(TIM2, LL_TIM_CLOCKSOURCE_INTERNAL);
  LL_TIM_SetTriggerOutput(TIM2, LL_TIM_TRGO_RESET);
  LL_TIM_DisableMasterSlaveMode(TIM2);
  /* USER CODE BEGIN TIM2_Init 2 */

  /* USER CODE END TIM2_Init 2 */

}

/**
  * @brief TIM6 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM6_Init(void)
{

  /* USER CODE BEGIN TIM6_Init 0 */

  /* USER CODE END TIM6_Init 0 */

  LL_TIM_InitTypeDef TIM_InitStruct = {0};

  /* Peripheral clock enable */
  LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_TIM6);

  /* TIM6 interrupt Init */
  NVIC_SetPriority(TIM6_DAC_IRQn, NVIC_EncodePriority(NVIC_GetPriorityGrouping(),1, 0));
  NVIC_EnableIRQ(TIM6_DAC_IRQn);

  /* USER CODE BEGIN TIM6_Init 1 */

  /* USER CODE END TIM6_Init 1 */
  TIM_InitStruct.Prescaler = 149;
  TIM_InitStruct.CounterMode = LL_TIM_COUNTERMODE_UP;
  TIM_InitStruct.Autoreload = 199;
  LL_TIM_Init(TIM6, &TIM_InitStruct);
  LL_TIM_DisableARRPreload(TIM6);
  LL_TIM_SetTriggerOutput(TIM6, LL_TIM_TRGO_RESET);
  LL_TIM_DisableMasterSlaveMode(TIM6);
  /* USER CODE BEGIN TIM6_Init 2 */

  /* USER CODE END TIM6_Init 2 */

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  LL_USART_InitTypeDef USART_InitStruct = {0};

  LL_GPIO_InitTypeDef GPIO_InitStruct = {0};

  LL_RCC_SetUSARTClockSource(LL_RCC_USART1_CLKSOURCE_PCLK2);

  /* Peripheral clock enable */
  LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_USART1);

  LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);
  /**USART1 GPIO Configuration
  PB6   ------> USART1_TX
  PB7   ------> USART1_RX
  */
  GPIO_InitStruct.Pin = HV_TX_Pin;
  GPIO_InitStruct.Mode = LL_GPIO_MODE_ALTERNATE;
  GPIO_InitStruct.Speed = LL_GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.OutputType = LL_GPIO_OUTPUT_PUSHPULL;
  GPIO_InitStruct.Pull = LL_GPIO_PULL_NO;
  GPIO_InitStruct.Alternate = LL_GPIO_AF_7;
  LL_GPIO_Init(HV_TX_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = HV_RX_Pin;
  GPIO_InitStruct.Mode = LL_GPIO_MODE_ALTERNATE;
  GPIO_InitStruct.Speed = LL_GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.OutputType = LL_GPIO_OUTPUT_PUSHPULL;
  GPIO_InitStruct.Pull = LL_GPIO_PULL_NO;
  GPIO_InitStruct.Alternate = LL_GPIO_AF_7;
  LL_GPIO_Init(HV_RX_GPIO_Port, &GPIO_InitStruct);

  /* USART1 DMA Init */

  /* USART1_TX Init */
  LL_DMA_SetPeriphRequest(DMA1, LL_DMA_CHANNEL_3, LL_DMAMUX_REQ_USART1_TX);

  LL_DMA_SetDataTransferDirection(DMA1, LL_DMA_CHANNEL_3, LL_DMA_DIRECTION_MEMORY_TO_PERIPH);

  LL_DMA_SetChannelPriorityLevel(DMA1, LL_DMA_CHANNEL_3, LL_DMA_PRIORITY_LOW);

  LL_DMA_SetMode(DMA1, LL_DMA_CHANNEL_3, LL_DMA_MODE_NORMAL);

  LL_DMA_SetPeriphIncMode(DMA1, LL_DMA_CHANNEL_3, LL_DMA_PERIPH_NOINCREMENT);

  LL_DMA_SetMemoryIncMode(DMA1, LL_DMA_CHANNEL_3, LL_DMA_MEMORY_INCREMENT);

  LL_DMA_SetPeriphSize(DMA1, LL_DMA_CHANNEL_3, LL_DMA_PDATAALIGN_BYTE);

  LL_DMA_SetMemorySize(DMA1, LL_DMA_CHANNEL_3, LL_DMA_MDATAALIGN_BYTE);

  /* USART1_RX Init */
  LL_DMA_SetPeriphRequest(DMA1, LL_DMA_CHANNEL_4, LL_DMAMUX_REQ_USART1_RX);

  LL_DMA_SetDataTransferDirection(DMA1, LL_DMA_CHANNEL_4, LL_DMA_DIRECTION_PERIPH_TO_MEMORY);

  LL_DMA_SetChannelPriorityLevel(DMA1, LL_DMA_CHANNEL_4, LL_DMA_PRIORITY_LOW);

  LL_DMA_SetMode(DMA1, LL_DMA_CHANNEL_4, LL_DMA_MODE_NORMAL);

  LL_DMA_SetPeriphIncMode(DMA1, LL_DMA_CHANNEL_4, LL_DMA_PERIPH_NOINCREMENT);

  LL_DMA_SetMemoryIncMode(DMA1, LL_DMA_CHANNEL_4, LL_DMA_MEMORY_INCREMENT);

  LL_DMA_SetPeriphSize(DMA1, LL_DMA_CHANNEL_4, LL_DMA_PDATAALIGN_BYTE);

  LL_DMA_SetMemorySize(DMA1, LL_DMA_CHANNEL_4, LL_DMA_MDATAALIGN_BYTE);

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  USART_InitStruct.PrescalerValue = LL_USART_PRESCALER_DIV1;
  USART_InitStruct.BaudRate = 115200;
  USART_InitStruct.DataWidth = LL_USART_DATAWIDTH_8B;
  USART_InitStruct.StopBits = LL_USART_STOPBITS_1;
  USART_InitStruct.Parity = LL_USART_PARITY_NONE;
  USART_InitStruct.TransferDirection = LL_USART_DIRECTION_TX_RX;
  USART_InitStruct.HardwareFlowControl = LL_USART_HWCONTROL_NONE;
  USART_InitStruct.OverSampling = LL_USART_OVERSAMPLING_16;
  LL_USART_Init(USART1, &USART_InitStruct);
  LL_USART_SetTXFIFOThreshold(USART1, LL_USART_FIFOTHRESHOLD_1_8);
  LL_USART_SetRXFIFOThreshold(USART1, LL_USART_FIFOTHRESHOLD_1_8);
  LL_USART_DisableFIFO(USART1);
  LL_USART_ConfigAsyncMode(USART1);

  /* USER CODE BEGIN WKUPType USART1 */

  /* USER CODE END WKUPType USART1 */

  LL_USART_Enable(USART1);

  /* Polling USART1 initialisation */
  while((!(LL_USART_IsActiveFlag_TEACK(USART1))) || (!(LL_USART_IsActiveFlag_REACK(USART1))))
  {
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  LL_USART_InitTypeDef USART_InitStruct = {0};

  LL_GPIO_InitTypeDef GPIO_InitStruct = {0};

  LL_RCC_SetUSARTClockSource(LL_RCC_USART2_CLKSOURCE_PCLK1);

  /* Peripheral clock enable */
  LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_USART2);

  LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
  /**USART2 GPIO Configuration
  PA2   ------> USART2_TX
  PA3   ------> USART2_RX
  */
  GPIO_InitStruct.Pin = SUP_TX_Pin;
  GPIO_InitStruct.Mode = LL_GPIO_MODE_ALTERNATE;
  GPIO_InitStruct.Speed = LL_GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.OutputType = LL_GPIO_OUTPUT_PUSHPULL;
  GPIO_InitStruct.Pull = LL_GPIO_PULL_NO;
  GPIO_InitStruct.Alternate = LL_GPIO_AF_7;
  LL_GPIO_Init(SUP_TX_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = SUP_RX_Pin;
  GPIO_InitStruct.Mode = LL_GPIO_MODE_ALTERNATE;
  GPIO_InitStruct.Speed = LL_GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.OutputType = LL_GPIO_OUTPUT_PUSHPULL;
  GPIO_InitStruct.Pull = LL_GPIO_PULL_NO;
  GPIO_InitStruct.Alternate = LL_GPIO_AF_7;
  LL_GPIO_Init(SUP_RX_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  USART_InitStruct.PrescalerValue = LL_USART_PRESCALER_DIV1;
  USART_InitStruct.BaudRate = 9600;
  USART_InitStruct.DataWidth = LL_USART_DATAWIDTH_8B;
  USART_InitStruct.StopBits = LL_USART_STOPBITS_1;
  USART_InitStruct.Parity = LL_USART_PARITY_NONE;
  USART_InitStruct.TransferDirection = LL_USART_DIRECTION_TX_RX;
  USART_InitStruct.HardwareFlowControl = LL_USART_HWCONTROL_NONE;
  USART_InitStruct.OverSampling = LL_USART_OVERSAMPLING_16;
  LL_USART_Init(USART2, &USART_InitStruct);
  LL_USART_SetTXFIFOThreshold(USART2, LL_USART_FIFOTHRESHOLD_1_8);
  LL_USART_SetRXFIFOThreshold(USART2, LL_USART_FIFOTHRESHOLD_1_8);
  LL_USART_DisableFIFO(USART2);
  LL_USART_ConfigAsyncMode(USART2);

  /* USER CODE BEGIN WKUPType USART2 */

  /* USER CODE END WKUPType USART2 */

  LL_USART_Enable(USART2);

  /* Polling USART2 initialisation */
  while((!(LL_USART_IsActiveFlag_TEACK(USART2))) || (!(LL_USART_IsActiveFlag_REACK(USART2))))
  {
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * Enable DMA controller clock
  */
static void MX_DMA_Init(void)
{

  /* Init with LL driver */
  /* DMA controller clock enable */
  LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMAMUX1);
  LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMA1);

  /* DMA interrupt init */
  /* DMA1_Channel2_IRQn interrupt configuration */
  NVIC_SetPriority(DMA1_Channel2_IRQn, NVIC_EncodePriority(NVIC_GetPriorityGrouping(),2, 0));
  NVIC_EnableIRQ(DMA1_Channel2_IRQn);
  /* DMA1_Channel3_IRQn interrupt configuration */
  NVIC_SetPriority(DMA1_Channel3_IRQn, NVIC_EncodePriority(NVIC_GetPriorityGrouping(),2, 0));
  NVIC_EnableIRQ(DMA1_Channel3_IRQn);
  /* DMA1_Channel4_IRQn interrupt configuration */
  NVIC_SetPriority(DMA1_Channel4_IRQn, NVIC_EncodePriority(NVIC_GetPriorityGrouping(),2, 0));
  NVIC_EnableIRQ(DMA1_Channel4_IRQn);

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  LL_GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOF);
  LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
  LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);

  /**/
  LL_GPIO_ResetOutputPin(ST_LED_GPIO_Port, ST_LED_Pin);

  /**/
  LL_GPIO_ResetOutputPin(LAMP_EN_GPIO_Port, LAMP_EN_Pin);

  /**/
  GPIO_InitStruct.Pin = ST_LED_Pin;
  GPIO_InitStruct.Mode = LL_GPIO_MODE_OUTPUT;
  GPIO_InitStruct.Speed = LL_GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.OutputType = LL_GPIO_OUTPUT_PUSHPULL;
  GPIO_InitStruct.Pull = LL_GPIO_PULL_NO;
  LL_GPIO_Init(ST_LED_GPIO_Port, &GPIO_InitStruct);

  /**/
  GPIO_InitStruct.Pin = LAMP_EN_Pin;
  GPIO_InitStruct.Mode = LL_GPIO_MODE_OUTPUT;
  GPIO_InitStruct.Speed = LL_GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.OutputType = LL_GPIO_OUTPUT_PUSHPULL;
  GPIO_InitStruct.Pull = LL_GPIO_PULL_NO;
  LL_GPIO_Init(LAMP_EN_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
