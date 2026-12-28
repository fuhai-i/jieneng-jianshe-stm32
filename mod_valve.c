#include "mod_valve.h"
#include "bsp.h"
#include "app_config.h"

static uint8_t  s_is_open = 0U;
static uint8_t  s_timed_out = 0U;
static uint32_t s_open_ms = 0U;
static uint32_t s_last_close_ms = 0U;

static uint32_t s_credit, s_account_ms;
static uint8_t s_cooling;

/* 通电按毫秒扣减，断电每两毫秒恢复一毫秒，复位后也强制冷却。 */
static void Account(uint32_t now)
{
    uint32_t dt = now - s_account_ms;
    if (s_is_open) {
        s_credit = dt >= s_credit ? 0U : s_credit - dt;
        s_account_ms = now;
    } else {
        uint32_t gain = dt / VALVE_RECOVERY_RATIO;
        s_credit = gain >= VALVE_BUDGET_MS - s_credit ? VALVE_BUDGET_MS : s_credit + gain;
        s_account_ms += gain * VALVE_RECOVERY_RATIO;
        if (now - s_last_close_ms >= VALVE_COOL_MS) { s_cooling = 0U; }
    }
}

void VALVE_Init(void)
{
    s_is_open = 0U;
    s_timed_out = 0U;
    s_open_ms = 0U;
    s_last_close_ms = BSP_GetTickMs();
    s_account_ms = s_last_close_ms;
    s_credit = 0U;
    s_cooling = 1U;
    BSP_ValveWrite(0U);
}

void VALVE_Open(uint32_t now_ms)
{
    /* 刚关闭未过最小间隔，或已触发超时保护，不允许再次吸合 */
    Account(now_ms);
    if (s_cooling || !s_credit || s_timed_out || ((now_ms - s_last_close_ms) < FSM_ACTUATOR_MIN_OFF_MS)) {
        return;
    }
    if (!s_is_open) {
        s_account_ms = now_ms;
        s_is_open = 1U;
        s_open_ms = now_ms;
        BSP_ValveWrite(VALVE_ACTIVE_LEVEL);
    }
}

void VALVE_Close(uint32_t now_ms)
{
    if (s_is_open) {
        Account(now_ms);
        s_cooling = 1U;
        s_is_open = 0U;
        s_last_close_ms = now_ms;
        BSP_ValveWrite(0U);
    }
}

void VALVE_Update(uint32_t now_ms)
{
    /* 线圈长时间通电会过热：到时强制释放并置超时标志，需 FSM 复位 */
    Account(now_ms);
    if (s_is_open && (!s_credit || now_ms - s_open_ms >= FSM_VALVE_MAX_ON_MS)) {
        VALVE_Close(now_ms);
        s_timed_out = 1U;
    }
}

void VALVE_ResetFault(void)
{
    s_timed_out = 0U;
}

uint8_t VALVE_IsOpen(void)      { return s_is_open; }
uint8_t VALVE_IsTimedOut(void)  { return s_timed_out; }
