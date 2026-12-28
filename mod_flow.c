#include "mod_flow.h"
#include "bsp.h"
#include "app_config.h"

/* 中断里只做计数与最小脉宽去抖，结算放到主循环，避免中断内做浮点运算 */
static volatile uint32_t s_pulse_total = 0U;
static volatile uint32_t s_last_pulse_ms = 0U;
static uint32_t s_settle_pulses = 0U;
static uint32_t s_last_settle_ms = 0U;
static float s_lpm = 0.0f;
static float s_total_liter = 0.0f;

void FLOW_Init(void)
{
    s_pulse_total = 0U;
    s_last_pulse_ms = 0U;
    s_settle_pulses = 0U;
    s_last_settle_ms = BSP_GetTickMs();
    s_lpm = 0.0f;
    s_total_liter = 0.0f;
}

void FLOW_OnPulseISR(uint32_t now_ms)
{
    /* 滤掉 <1 ms 的毛刺脉冲（YF-S201 最大频率下脉冲间隔也远大于 1 ms） */
    if ((now_ms - s_last_pulse_ms) < FLOW_MIN_PULSE_WIDTH_MS) {
        return;
    }
    s_last_pulse_ms = now_ms;
    s_pulse_total++;
}

void FLOW_Update(uint32_t now_ms)
{
    uint32_t cur;
    uint32_t delta;
    uint32_t dt;

    if ((now_ms - s_last_settle_ms) < FLOW_SETTLE_MS) {
        return;
    }

    dt = now_ms - s_last_settle_ms;
    s_last_settle_ms = now_ms;

    cur = s_pulse_total;                 /* 32 位对齐读，Cortex-M3 上为原子操作 */
    delta = cur - s_settle_pulses;
    s_settle_pulses = cur;

    /* 累计流量：脉冲数 / 450 脉冲每升 */
    s_total_liter += (float)delta / FLOW_PULSES_PER_LITER;
    /* 流速：(脉冲 / 秒) / 450 * 60 = 脉冲 * 60 / (450 * dt_ms / 1000) */
    s_lpm = ((float)delta * 60000.0f) /
            (FLOW_PULSES_PER_LITER * (float)dt);
}

float FLOW_GetLpm(void)         { return s_lpm; }
float FLOW_GetTotalLiter(void)  { return s_total_liter; }
uint32_t FLOW_GetPulseCount(void) { return s_pulse_total; }
uint32_t FLOW_GetLastPulseMs(void) { return s_last_pulse_ms; }
