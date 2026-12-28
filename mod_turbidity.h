#ifndef __MOD_TURBIDITY_H
#define __MOD_TURBIDITY_H

#include <stdint.h>

/* 浊度模块：AZDM01 AO 经 15k/15k 分压 -> PA0 ADC1_IN0
 * 中值滤波去毛刺 + 滑动平均 + 变化率计算；单位统一使用 mV（传感器 AO 端电压）。 */

void  TURB_Init(void);
void  TURB_Update(uint32_t now_ms);   /* 主循环调用，按 100 ms 周期采样 */

uint8_t TURB_Valid(void);
uint32_t TURB_SampleTime(void);
float TURB_GetAoMv(void);     /* 滤波后 AO 电压（mV，已还原分压） */
float TURB_GetPa0Mv(void);    /* 滤波后 PA0 引脚电压（mV） */
float TURB_GetRateMvPerSec(void); /* 变化率（mV/s，正值表示 AO 升高，仅供观察） */
uint16_t TURB_GetRawAdc(void);

#endif /* __MOD_TURBIDITY_H */
