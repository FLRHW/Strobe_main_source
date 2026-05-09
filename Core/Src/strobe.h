/*
 * strobe.h
 *
 *  Created on: Sep 17, 2025
 *      Author: Felipe
 */

#ifndef SRC_STROBE_H_
#define SRC_STROBE_H_

void strobe_main(void);
void uDMA1_Channel3_IRQHandler(void);
void uDMA1_Channel4_IRQHandler(void);
void uTIM6_IRQHandler(void);
void uTIM2_IRQHandler(void);


#endif /* SRC_STROBE_H_ */
