#ifndef __MOD_FLOW_H
#define __MOD_FLOW_H

#include <stdint.h>

/* 流量计模块：PA6 (EXTI6) 脉冲计数，1 s 结算流速与累计水量 */

void  FLOW_Init(void);
void  FLOW_OnPulseISR(uint32_t now_ms);  /* 由 BSP_OnFlowPulse 调用，中断上下文 */

/* 主循环周期调用（建议每 1 ms 或更频繁），负责 1 s 结算 */
void  FLOW_Update(uint32_t now_ms);

float FLOW_GetLpm(void);        /* 瞬时流速 L/min */
float FLOW_GetTotalLiter(void); /* 累计水量 L */
uint32_t FLOW_GetPulseCount(void);
uint32_t FLOW_GetLastPulseMs(void);      /* 最近一次有效脉冲时间戳，用于无流量检测 */

#endif /* __MOD_FLOW_H */
