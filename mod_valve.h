#ifndef __MOD_VALVE_H
#define __MOD_VALVE_H

#include <stdint.h>

/* 电磁阀模块：PB9 -> ULN2003A IN2（高电平吸合；IN1 已损坏废弃）
 * 带最小关断间隔与单次最长通电保护。 */

void    VALVE_Init(void);
void    VALVE_Open(uint32_t now_ms);   /* 请求吸合（受保护逻辑约束） */
void    VALVE_Close(uint32_t now_ms);  /* 请求释放 */
void    VALVE_Update(uint32_t now_ms); /* 主循环周期调用，执行超时保护 */
uint8_t VALVE_IsOpen(void);
uint8_t VALVE_IsTimedOut(void);        /* 超过最大通电时间后置位 */
void    VALVE_ResetFault(void);        /* 清除超时锁存，需先断电 */

#endif /* __MOD_VALVE_H */
