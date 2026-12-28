#ifndef __APP_FSM_H
#define __APP_FSM_H

#include <stdint.h>

/* 三模块联动状态机：流量计(PA6) + 电磁阀(PB9->IN2) + 浊度(PA0)
 * 水泵(PB8) 作为执行器参与注水/排水，SWD(PA13/PA14) 全程保留。
 *
 * 流程：IDLE -> FILL(注水+计量) -> SETTLE(停流稳定) -> CHECK(浊度判定)
 *       ├─ 已干净 -> DONE(可跳过漂洗)
 *       └─ 仍浑浊 -> DRAIN(排水) -> DONE
 *       任意异常 -> FAULT(全部关断，需复位) */

typedef enum {
    FSM_STATE_IDLE = 0,
    FSM_STATE_FILL,
    FSM_STATE_SETTLE,
    FSM_STATE_CHECK,
    FSM_STATE_DRAIN,
    FSM_STATE_DONE,
    FSM_STATE_FAULT
} AppState_t;

typedef enum {
    FSM_FAULT_NONE = 0,
    FSM_FAULT_NO_FLOW,      /* 注水时无流量超时（泵干转/阀未开/管路堵） */
    FSM_FAULT_FILL_TIMEOUT, /* 注水量未达目标 */
    FSM_FAULT_VALVE_TIMEOUT,/* 电磁阀单次通电超时 */
    FSM_FAULT_CHECK_TIMEOUT,
    FSM_FAULT_ADC, FSM_FAULT_PUMP_TIMEOUT, FSM_FAULT_INTERLOCK,
    FSM_FAULT_DRAIN_DISABLED, FSM_FAULT_CONFIG, FSM_FAULT_STATE
} AppFault_t;

typedef struct {
    AppState_t state;
    AppFault_t fault;
    uint8_t    clean_result;     /* 1=判定已干净，0=仍浑浊/未判定 */
    float      ao_mv;            /* 当前浊度 AO 电压 */
    float      rate_mv_s;        /* 浊度变化率 */
    float      flow_lpm;         /* 瞬时流量 */
    float      total_liter;      /* 累计流量 */
    uint8_t    pump_on;
    uint8_t    adc_valid;
    uint8_t    valve_on;
} AppSnapshot_t;

void          APP_Init(void);
void          APP_Start(void);       /* 触发一轮：IDLE/DONE -> FILL */
void          APP_Stop(void);        /* 立即安全停机 -> IDLE */
void          APP_ResetFault(void);  /* FAULT -> IDLE，清除保护标志 */
void          APP_Update(uint32_t now_ms);  /* 主循环周期调用 */
AppState_t    APP_GetState(void);
AppSnapshot_t APP_GetSnapshot(void);

#endif /* __APP_FSM_H */
