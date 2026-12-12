/*
 * strobe.c
 *
 *  Created on: Sep 17, 2025
 *      Author: Felipe
 */

// ------------------------- 		INCLUDES 		-------------------------

#include <stdint.h>
#include <stdbool.h>
#include "stm32g4xx_ll_gpio.h"
#include "stm32g4xx_ll_adc.h"
#include "stm32g4xx_ll_utils.h"
#include "stm32g4xx_ll_tim.h"
#include "stm32g4xx_ll_dma.h"
#include "stm32g4xx_ll_usart.h"
#include "strobe_link_hw.h"

// ------------------------- 		DEFINES 		-------------------------

#define LED_TOGGLE_PER		500				// Time to toggle LED status, in ms
#define UART_TX_PER			50				// Time between subsequent UART transmissions, in ms
#define DURINI				20				// Default flash duration, in us
#define DURMIN				10				// Minimum flash duration, in us
#define DURMAX				800000			// Maximum flash duration, in us
#define FREQINI				100				// Default flashing frequency, 1 = 0.01 Hz / 100 = 1 Hz
#define FREQMIN				5				// Minimum flashing frequency 1 = 0.01 Hz
#define FREQMAX				20000			// Maximum flashing frequency 1 = 0.01 Hz
#define SUPINI				600				// Default demanded supply voltage, in V
#define SUPMIN				400				// Minimum demanded supply voltage, in V
#define SUPMAX				1000			// Maximum demanded supply voltage, in V
#define BUSINI				300				// Initialisation value for measured bus voltage, before any measurement takes place
#define BUSMIN				400				// Minimum limiting value for measurement of bus voltage - for error checking
#define BUSMAX				1000			// Maximum limiting value for measurement of bus voltage - for error checking
#define POWERINI			1				// Initialisation value for measured power consumption, before any measurement takes place
#define POWERMIN			0				// Minimum limiting value for measurement of power consumption - for error checking
#define POWERMAX			1000			// Maximum limiting value for measurement of power consumption - for error checking
#define IPEAKINI			0				// Initialisation value for measured lamp peak current, before any measurement takes place
#define IPEAKMIN			0				// Minimum limiting value for measurement of lamp peak current - for error checking
#define IPEAKMAX			999				// Maximum limiting value for measurement of lamp peak current - for error checking
#define ENERGYINI			0				// Initialisation value for calculated initial pulse energy
#define BRESINI				300				// Initialisation value for measured bus voltage after pulse is complete - initialiased with same value as BUSINI
#define VCOLINI				0				// Initialisation value for measured collector voltage during pulse
#define RX_SIZE				10				// Amount of bytes to be received from the UART
#define TX_SIZE				19				// Amount of bytes to be transmitted by the UART
//#define MEASCNT				5				// Amount of measured parameters
#define	LIM_PERCENT			50				// Duty cycle limit in percentage
#define	TICK_ADJ			15				// Empirical increase to ON time, to make real output match set point
#define	PL1_DUR				10				// Duration of PL1 state in terms of number of main cycles; 10 =~ 60 us
#define	TIM6_TPMS			4				// Number of TIM6 interrupts per ms
#define CAPAC				400				// Capacitance in uF

// ------------------------- 		MACROS			-------------------------

#define LED_ON				LL_GPIO_ResetOutputPin(GPIOA, LL_GPIO_PIN_8)
#define LED_OFF				LL_GPIO_SetOutputPin(GPIOA, LL_GPIO_PIN_8)
#define LED_TOG				LL_GPIO_TogglePin(GPIOA, LL_GPIO_PIN_8);
#define LAMP_ON				LL_GPIO_SetOutputPin(GPIOA, LL_GPIO_PIN_11)
#define LAMP_OFF			LL_GPIO_ResetOutputPin(GPIOA, LL_GPIO_PIN_11)
#define GET_BYTE(x, n)		((uint8_t)((x) >> (8 * (n)) & 0xFF))			// Returns the nth byte of x

// ------------------------- 		ENUMS			-------------------------

enum ParamTypes {							// Requested operation parameters (received over UART)
	DURATION,								// Lamp ON time (flash duration)
	FREQUENCY,								// Repetition rate
	SUPPLY,									// Supply voltage
	PARAMS };

enum MeasTypes {							// Measured operating conditions (transmitted over UART)
	BUS,									// Supply voltage
	POWER,									// Power consumption
	IPEAK,									// Peak lamp current
	ENERGY,									// Pulse energy
	BRES,									// Residual voltage on the bus after pulse is complete
	VCOL,									// IGBT collector voltage during pulse
	MEASUREMENTS };

enum ADC1Types {							// Data measured by ADC1
	PFCOUTV,								// PFC board output voltage (SH1000)
	PCFINV,									// PFC board input voltage (SH240)
	PFCINC,									// PFC board input current (I_SH240)
	PFCOUTC,								// PFC board output current (I_SH1000)
	ADC1CHNUM };

enum ADC2Types {							// Data measured by ADC2
	LAMPPV,									// Voltage on the lamp positive terminal
	ILAMP,									// Lamp current
	LAMPMV,									// Voltage on the lamp negative terminal
	ADC2CHNUM };

// ------------------------- 		VARIABLES 		-------------------------

volatile uint32_t milliseconds = 0;			// Uptime counter / general use

volatile bool outen = false;				// Tracks in SW the state of output signal (lamp drive) - quicker to read it than to read IOs
volatile bool force_upd = false;			// Indicates when an update of timer parameters is requested immediately (mid cycle)
volatile bool tick_upd = false;				// Indicates new ON/OFF times requested

volatile uint16_t adc2_out[ADC2CHNUM];		// DMA dumps ADC2 readings here
uint16_t adc2_bkp[ADC2CHNUM];				// Copy of latest ADC2 values - To measure on board operating conditions

//uint8_t meas_data[RX_SIZE];

int32_t param_req[PARAMS] = {DURINI, FREQINI, SUPINI};// Stores desired Flash Duration, Frequency and Supply voltage
const uint16_t param_min[PARAMS] = {DURMIN, FREQMIN, SUPMIN};
const uint32_t param_max[PARAMS] = {DURMAX, FREQMAX, SUPMAX};
//uint8_t maxpos_par[PARAMS] = {6, 5, 4};	// Stores maximum number of digits for each parameter

int32_t meas[MEASUREMENTS] = {BUSINI, POWERINI, IPEAKINI, ENERGYINI, BRESINI, VCOLINI};	// Buffer for decoded "meas_data"
//const uint16_t meas_min[MEASUREMENTS] = {BUSMIN, POWERMIN, IPEAKMIN};
//const uint16_t meas_max[MEASUREMENTS] = {BUSMAX, POWERMAX, IPEAKMAX};
//uint8_t maxpos_meas[MEASCNT] = {4, 4, 3};	// Stores maximum number of digits for each measurement

// Variables to record pulse characteristics
volatile int32_t tick_l;
volatile int32_t tick_h;
volatile int32_t tick_l_tmp;
volatile int32_t tick_h_tmp;

// ------------------------- 	INTERRUPT HANDLERS 	-------------------------

void uDMA1_Channel3_IRQHandler(void){sw_tx_irq();}
void uDMA1_Channel4_IRQHandler(void){sw_rx_irq(milliseconds);}

void uTIM6_IRQHandler(void) {				// Currently running @ 5 kHz. Creates system time
	static uint8_t msec_cnt = 0;
	if (LL_TIM_IsActiveFlag_UPDATE(TIM6)) {	// Confirms interrupt is due to timer update
        LL_TIM_ClearFlag_UPDATE(TIM6);
		if (msec_cnt++ == TIM6_TPMS) {		// Pre-scaling (increases milliseconds counter every TIM6_TPMS [ticks per ms] interrupts)
        	milliseconds++;
        	msec_cnt = 0;
		}
	}
}

void uTIM2_IRQHandler(void) {				// Controls lamp output - temporary solution, ideally to be fully controlled by HW PWM
    LL_TIM_ClearFlag_UPDATE(TIM2);
    if (outen) {							// Lamp was enabled
		LAMP_OFF;
		outen = false;
		LL_TIM_SetAutoReload(TIM2, tick_l);
	} else {								// Lamp was disabled
		LL_TIM_SetAutoReload(TIM2, tick_h);
		LAMP_ON;
		outen = true;
	}
	if (force_upd) {						// Forces update mid-cycle (to reduce latency when desired) - will alter current cycle so best used sparingly
		LAMP_OFF;
		force_upd = false;
		outen = false;
		tick_upd = false;
		tick_l = tick_l_tmp;
		tick_h = tick_h_tmp;
		LL_TIM_SetAutoReload(TIM2, tick_l);
	}
    if (tick_upd) {							// If not forced, updates parameters only after dealing with current interrupt
		tick_upd = false;
		tick_l = tick_l_tmp;
		tick_h = tick_h_tmp;
	}
}


// ------------------------- 	OTHER FUNCTIONS		-------------------------

void calc_freq_dur (void) {
	uint32_t limit_duration = LIM_PERCENT *(1000000/param_req[FREQUENCY]);	// Calculates maximum flash duration for the new requested frequency
	if (param_req[DURATION] > limit_duration) {
		param_req[DURATION] = limit_duration;
	}
	tick_h_tmp = ((375 * param_req[DURATION]) / 10) + TICK_ADJ;				// 375/10 = 37.5 = Number of PSC clock cycles for 1 us (1 us / 26.67 ns = 37.5)
	tick_l_tmp = (3750000000 / param_req[FREQUENCY]) - tick_h_tmp; 			// 3750000000 = Clock post PSC (37500000 Hz) * 100 (numeric representation chosen for 1 Hz = 100 in param_req[FREQUENCY])
	tick_upd = true;
	if ((tick_l_tmp != tick_l) && (tick_l > 37500000)) {					// If currently switching at low frequency (< 1 Hz) and parameter changes
		force_upd = true;
		LL_TIM_GenerateEvent_UPDATE(TIM2);									// Forces interruption to reduce operation latency
	}
	// NEEDS DEBUG, inputs 35.6 Hz & 399.010 ms generate odd output
}

void strobe_config(void) {					// Carries out general configuration for the board
	calc_freq_dur();
//	LL_Init1msTick(SystemCoreClock);		// Required as auto generated code only initialises HAL system tick (due to USB relying on it)

	// ADC1 not configured by generated main.c; defer supply acquisition.

	// DMA configuration to automatically read ADC 2 conversion results	----------------------------------------------------------
	LL_DMA_ConfigAddresses(
	    DMA1,
	    LL_DMA_CHANNEL_2,
	    LL_ADC_DMA_GetRegAddr(ADC2, LL_ADC_DMA_REG_REGULAR_DATA),
	    (uint32_t)adc2_out,
	    LL_DMA_DIRECTION_PERIPH_TO_MEMORY
	);
	LL_DMA_SetDataLength(DMA1, LL_DMA_CHANNEL_2, ADC2CHNUM);
	LL_DMA_EnableChannel(DMA1, LL_DMA_CHANNEL_2);

	LL_ADC_StartCalibration(ADC2, LL_ADC_SINGLE_ENDED);	// Calibrates, enables and starts ADC
	while (LL_ADC_IsCalibrationOnGoing(ADC2));
	LL_mDelay(1);
	LL_ADC_Enable(ADC2);
	while (!LL_ADC_IsActiveFlag_ADRDY(ADC2));
	LL_ADC_REG_StartConversion(ADC2);


	// Timer 2 configuration --------------------------------------------------------------------------------------------
	LAMP_OFF;
	tick_l = tick_l_tmp;
	tick_h = tick_h_tmp;
	LL_TIM_EnableIT_UPDATE(TIM2);    		// Enable update event interrupt for timer 2
	LL_TIM_GenerateEvent_UPDATE(TIM2); 		// Forces interruption
	LL_TIM_EnableCounter(TIM2);      		// Start counting


	// Timer 6 configuration --------------------------------------------------------------------------------------------
	LL_TIM_EnableIT_UPDATE(TIM6);    		// Enable update event interrupt for timer 6
	LL_TIM_GenerateEvent_UPDATE(TIM6); 		// Forces interruption
	LL_TIM_EnableCounter(TIM6);      		// Start counting


    sw_hw_init();
}

static uint32_t request_boot,request_id,result_id,pending_id,configured_id;
static uint32_t original[3],configured_width=20,configured_freq=100,configured_supply=600;
static uint8_t request_result,limitation;
static uint32_t pulse_generation,pulse_stamp,sim_generation;
static bool sample_valid,settings_recent;
static uint32_t settings_last;
static void receive_frame(const SWFrame *f,bool changed){
    (void)changed;
    if(f->type!=SW_SETTINGS)return;
    const uint8_t *p=f->p;uint32_t id=sw_get32(p),tuple[3]={sw_get32(p+8),sw_get16(p+12),sw_get16(p+14)};
    if(!sw_boot||!f->boot||sw_get32(p+4)!=sw_boot)return;
    if(request_boot!=f->boot){
        request_boot=f->boot;request_id=configured_id=pending_id=0;
    }
    result_id=id;
    if(!sw_settings_valid(p)){request_result=4;return;}
    if(request_id==id){
        if(memcmp(original,tuple,sizeof tuple)){request_result=6;return;}
        settings_recent=true;settings_last=milliseconds;
        request_result=pending_id==id?1:(configured_id==id?(limitation?3:2):7);return;
    }
    if(request_id&&(uint32_t)(id-request_id)>=0x80000000u){request_result=6;return;}
    settings_recent=true;settings_last=milliseconds;request_id=id;
    memcpy(original,tuple,sizeof tuple);
    /* Preserve the original timer algorithm; atomic staging prevents the
     * update ISR observing a partially staged tuple. */
    uint32_t primask=__get_PRIMASK();__disable_irq();
    for(uint8_t i=0;i<3;++i)param_req[i]=(int32_t)tuple[i];
    calc_freq_dur();pending_id=id;request_result=1;
    __set_PRIMASK(primask);
}
static void link_loss(void){settings_recent=false;}
static void update_configured(void){
    uint32_t primask=__get_PRIMASK();__disable_irq();
    if(pending_id&&!tick_upd&&!force_upd){
        configured_id=pending_id;pending_id=0;
        configured_width=(uint32_t)param_req[DURATION];configured_freq=(uint32_t)param_req[FREQUENCY];configured_supply=(uint32_t)param_req[SUPPLY];
        limitation=configured_width!=original[DURATION]?1u:0u;
        if(result_id==configured_id)request_result=limitation?3u:2u;
    }
    __set_PRIMASK(primask);
}
static void send_telemetry(uint32_t now){
    uint8_t p[110]={0};
    sw_put32(p,request_boot);sw_put32(p+4,result_id);sw_put32(p+8,configured_id);
    sw_put32(p+12,configured_width);sw_put16(p+16,(uint16_t)configured_freq);sw_put16(p+18,(uint16_t)configured_supply);
    p[20]=request_result;p[21]=limitation;p[22]=0;p[23]=7; // configured settings only; output/fault/count reporting not validated
    uint16_t valid=0,sim=0,est=0;
    if(sample_valid){
        for(uint8_t i=0;i<6;++i)if(meas[i]>=0&&(uint32_t)meas[i]<=UINT32_MAX/1000u){
            sw_put32(p+52+4u*i,(uint32_t)meas[i]*1000u);valid|=(uint16_t)(1u<<i);
        }
        est=valid&((1u<<POWER)|(1u<<ENERGY));
        sw_put32(p+32,pulse_generation);sw_put32(p+36,pulse_stamp);
    }
    /* Synthetic fields never enter meas[] or physical control paths. */
    uint32_t ramp=sim_generation%100u;
    const uint32_t dummy[7]={10000u+ramp*100u,230000u+ramp*10u,500u+ramp,600000u+ramp*50u,100u+ramp,20u+ramp,100u+ramp};
    for(uint8_t i=0;i<7;++i){sw_put32(p+76+4u*i,dummy[i]);sim|=(uint16_t)(1u<<(6u+i));}
    valid|=sim;sw_put16(p+26,valid);sw_put16(p+28,sim);sw_put16(p+30,est);
    sw_put32(p+104,sim_generation+1u);
    if(sw_send(SW_TELEMETRY,p,now))++sim_generation;
}

void strobe_main() {
	uint32_t LED_tog_t = 0, uart_tr_t = 0, diag_t = 0, PL1_cnt = 0;
	uint16_t vb_min = 4095, ip_max = 0, vc_max = 0, vb_max = 0, vco = 0;
	LED_OFF;
	strobe_config();

	enum {
		PH,				// Pulse high (Lamp is ON)
		PL1,			// Pulse low phase 1 (Lamp has just turned OFF)
		PL2				// Pulse low phase 2 (Lamp has been turned OFF for a while and time was given for bus to recover)
	} cycle = PL2;

	while (1) {
		if (milliseconds > LED_tog_t) {			// Blinks alive LED at 1 Hz 50 %
			LED_tog_t = milliseconds + LED_TOGGLE_PER;
			//LED_TOG;
		}

        uint32_t now=milliseconds;
        sw_poll(now,SW_SETTINGS,16,receive_frame,link_loss);
        update_configured();
        if(settings_recent&&(uint32_t)(milliseconds-settings_last)>=1000u){settings_recent=false;sw_peer.seen=false;++sw_stats[7];}
        if((uint32_t)(now-uart_tr_t)>=UART_TX_PER){uart_tr_t=now;send_telemetry(now);}
        if((uint32_t)(now-diag_t)>=1000u&&!LL_DMA_IsEnabledChannel(DMA1,LL_DMA_CHANNEL_3)&&LL_USART_IsActiveFlag_TC(USART1)){
            diag_t=now;sw_diag(now,1,0);
        }

		/*
		U_SH1000	adc1 0
		U_SH240		adc1 1
		I_SH240		adc1 2
		I_SH1000	adc1 3
		U_L			adc2 0	Vb
		I_P			adc2 1
		U_C			adc2 2	Vc
		*/

		if (LL_ADC_IsActiveFlag_EOS(ADC2)) {		// Checks end of conversion sequence for ADC 2
			LL_ADC_ClearFlag_EOS(ADC2);
			for (uint8_t ch = 0; ch < ADC2CHNUM; ch++) {
				adc2_bkp[ch] = adc2_out[ch]; // saves a copy of ADC values before allowing new ADC conversion
			}
			LL_ADC_REG_StartConversion(ADC2);
			switch (cycle) {
				case PH:
					if (outen) {
						if (adc2_bkp[LAMPPV] < vb_min) vb_min = adc2_bkp[LAMPPV];	// Tracks minimum bus voltage
						if (adc2_bkp[ILAMP] > ip_max) ip_max = adc2_bkp[ILAMP];		// Tracks maximum lamp current
						if (adc2_bkp[LAMPMV] > vc_max) vc_max = adc2_bkp[LAMPMV];	// Tracks maximum IGBT collector voltage while lamp is ON
						//if vc > lim -> cuts pulse
					} else {
						PL1_cnt = 0;
						cycle = PL1;
					}
					break;

				case PL1:
					if (adc2_bkp[LAMPPV] < vb_min) vb_min = adc2_bkp[LAMPPV];	// Tracks minimum bus voltage - assumes a delay in cutting the lamp after the driving pulse is removed
					if (adc2_bkp[ILAMP] > ip_max) ip_max = adc2_bkp[ILAMP];		// Tracks maximum lamp current - assumes a delay in cutting the lamp after the driving pulse is removed
					if (adc2_bkp[LAMPMV] > vco) vco = adc2_bkp[LAMPMV];			// Tracks maximum IGBT collector voltage while lamp is OFF
					if (PL1_cnt++ > PL1_DUR) {	// Last cycle @ PL1
						//calc Ipk, PWR/DE, Vb
						meas[BUS] = (vb_max*1137)/4550;		// Calculates bus voltage just before pulse was applied
						meas[BRES] = (vb_min*1137)/4550;	// Calculates bus voltage at the end of pulse
						meas[IPEAK] = (ip_max*44)/273;		// Calculates lamp peak current
						meas[VCOL] = (vc_max*1137)/4550;
						if (meas[BUS] >= meas[BRES]) {		// Calculates pulse energy based on bus voltage drop after pulse
							meas[ENERGY] = CAPAC*(meas[BUS]*meas[BUS]-meas[BRES]*meas[BRES])/(2*1000000);
						} else {
							meas[ENERGY] = 0;
						}
						meas[POWER] = meas[ENERGY]*param_req[FREQUENCY]/100;	// Calculates power based on measured pulse energy and operating frequency
                        sample_valid=true;++pulse_generation;pulse_stamp=milliseconds;
						vb_min = 4095;
						ip_max = 0;
						vb_max = 0;
						vc_max = 0;
						vco = 0;
						cycle = PL2;
						LED_TOG;
					}
					break;

				case PL2:
					if (adc2_bkp[LAMPPV] > vb_max) vb_max = adc2_bkp[LAMPPV];	// Tracks maximum bus voltage
					if (outen) {
						vc_max = 0;
						cycle = PH;
						LED_TOG;
					}
					break;

				default:
					cycle = PL2;
					break;

			}
		}
	}
}






// ------------------------- 		INCLUDES 		-------------------------

//#include "stm32g4xx_ll_rcc.h"
//#include "stm32g4xx_ll_system.h"
//#include "stm32g4xx_ll_gpio.h"
//#include "stm32g4xx_ll_exti.h"
//#include "stm32g4xx_ll_bus.h"
//#include "stm32g4xx_ll_cortex.h"
//#include "stm32g4xx_ll_pwr.h"
//#include "stm32g4xx_ll_i2c.h"



// ------------------------- 		DEFINES 		-------------------------

//#define	MAX_BIN				7
//#define	SETTLE_CNT			4
//#define	HIST				5
//#define	SEL_TIME			5000			// Time to change the requested parameter, in ms
//#define HOLD_TIME			200				// Time to ignore button press request after a previous press, in ms
//#define INC_DEC_TIME		50
//#define SCREEN_REFRESH_PER	50				// Time between subsequent screen updates, in ms

//		#define	TICK_L_INI			371250//37499625// Initial lamp OFF time
//		#define	TICK_H_INI			3750//375// Initial lamp ON time


//#define ADC1CHNUM			4				// Number of ADC1 inputs in use
//#define ADC2CHNUM			3				// Number of ADC2 inputs in use

//#define SEP					1


//#define	LAMP_STATUS		LL_GPIO_IsOutputPinSet(GPIOA, LL_GPIO_PIN_11)


// Signals to help debugging
#define ON_7			LL_GPIO_SetOutputPin(GPIOA, LL_GPIO_PIN_7)
#define OFF_7			LL_GPIO_ResetOutputPin(GPIOA, LL_GPIO_PIN_7)
#define ON_12			LL_GPIO_SetOutputPin(GPIOA, LL_GPIO_PIN_12)
#define OFF_12			LL_GPIO_ResetOutputPin(GPIOA, LL_GPIO_PIN_12)
#define ON_15			LL_GPIO_SetOutputPin(GPIOA, LL_GPIO_PIN_15)
#define OFF_15			LL_GPIO_ResetOutputPin(GPIOA, LL_GPIO_PIN_15)

