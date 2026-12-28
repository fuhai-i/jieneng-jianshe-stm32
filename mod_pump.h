#ifndef __MOD_PUMP_H
#define __MOD_PUMP_H

#include <stdint.h>

/* 水泵模块：PB8 -> WAAX N-MOSFET V1.4 IO（高电平开泵）
 * 带最小关断间隔，防止频繁启停冲击；干转保护由 FSM 的无流量超时实现。 */

void    PUMP_Init(void);
void    PUMP_On(uint32_t now_ms);
void    PUMP_Off(uint32_t now_ms);
void    PUMP_Update(uint32_t now_ms);  /* 独立最长运行保护 */
uint8_t PUMP_TimedOut(void);
void PUMP_ResetFault(void);
uint8_t PUMP_IsOn(void);

#endif /* __MOD_PUMP_H */
