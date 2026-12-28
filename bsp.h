#ifndef __BSP_H
#define __BSP_H

#include <stdint.h>

/* 寄存器级 BSP：时钟、GPIO、ADC1、EXTI6、SysTick
 * 所有寄存器直接访问，不依赖标准外设库。 */

void     BSP_Init(void);
void     BSP_EnableFlow(void);
void     BSP_FeedWatchdog(void);
uint8_t  BSP_ADC_Valid(void);
uint32_t BSP_GetTickMs(void);

/* ADC1 单次采样 PA0（ADC_IN0），返回 12 位原始值 0..4095 */
uint16_t BSP_ADC_ReadPA0(void);

/* PB8 水泵 / PB9 电磁阀底层输出（0=关，1=开） */
void     BSP_PumpWrite(uint8_t on);
void     BSP_ValveWrite(uint8_t on);

/* 给既有工程中断调用的钩子（见 app_config.h 中断开关） */
void     BSP_Tick1ms(void);
void     BSP_OnFlowPulse(void);

#endif /* __BSP_H */
