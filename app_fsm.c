#include "app_fsm.h"
#include "app_config.h"
#include "bsp.h"
#include "mod_flow.h"
#include "mod_turbidity.h"
#include "mod_valve.h"
#include "mod_pump.h"

static AppState_t    s_state = FSM_STATE_IDLE;
static AppFault_t    s_fault = FSM_FAULT_NONE;
static uint8_t       s_clean_result = 0U;
static uint8_t       s_confirm_cnt = 0U;
static uint32_t      s_state_ms = 0U;
static AppSnapshot_t s_snap;

/* 统一关断：任何停机/故障路径都必须走这里，保证泵与阀同时释放 */
static void SafeShutdown(uint32_t now_ms)
{
    PUMP_Off(now_ms);
    VALVE_Close(now_ms);
}

static void EnterState(AppState_t next, uint32_t now_ms)
{
    s_state = next;
    s_state_ms = now_ms;
}

static uint32_t s_seen, s_base, s_window_count, s_window_ms, s_last_flow_ms;
static uint32_t s_check_ms, s_sample_ms;
static uint8_t s_valve_started;

static void Fault(AppFault_t reason, uint32_t now)
{
    SafeShutdown(now);
    if (s_state != FSM_STATE_FAULT) {
        s_fault = reason;
        s_clean_result = 0U;
        EnterState(FSM_STATE_FAULT, now);
    }
}

void APP_Init(void)
{
    SafeShutdown(BSP_GetTickMs());
    s_state = FSM_STATE_IDLE;
    s_fault = FSM_FAULT_NONE;
    s_clean_result = 0U;
}

void APP_Start(void)
{
    uint32_t now = BSP_GetTickMs();
    if (s_state != FSM_STATE_IDLE && s_state != FSM_STATE_DONE) { return; }
    if (!FLOW_INPUT_VERIFIED || !TURB_DIRECTION_VERIFIED) {
        Fault(FSM_FAULT_CONFIG, now);
        return;
    }
    s_clean_result = s_confirm_cnt = s_valve_started = 0U;
    EnterState(FSM_STATE_FILL, now);
}

void APP_Stop(void)
{
    uint32_t now = BSP_GetTickMs();
    SafeShutdown(now);
    s_clean_result = 0U;
    if (s_state != FSM_STATE_FAULT) { EnterState(FSM_STATE_IDLE, now); }
}

void APP_ResetFault(void)
{
    if (s_state != FSM_STATE_FAULT || !TURB_Valid()) { return; }
    uint32_t now = BSP_GetTickMs();
    SafeShutdown(now);
    PUMP_ResetFault();
    VALVE_ResetFault();
    s_fault = FSM_FAULT_NONE;
    EnterState(FSM_STATE_IDLE, now);
}

/* 用本轮脉冲差检查连续断流及窗口最低流量，零星毛刺不能重置窗口。 */
static void WatchFlow(uint32_t now)
{
    uint32_t count = FLOW_GetPulseCount();
    if (count != s_seen) {
        s_seen = count;
        s_last_flow_ms = now;
    }
    if (now - s_last_flow_ms >= FSM_NOFLOW_TIMEOUT_MS ||
        (now - s_window_ms >= FLOW_WATCH_MS &&
         count - s_window_count < FLOW_MIN_PULSES)) {
        Fault(FSM_FAULT_NO_FLOW, now);
    } else if (now - s_window_ms >= FLOW_WATCH_MS) {
        s_window_ms = now;
        s_window_count = count;
    }
}

static void RunWater(uint32_t now, uint8_t fill)
{
    uint32_t elapsed = now - s_state_ms;
    if (fill) {
        if (elapsed >= FSM_FILL_TIMEOUT_MS) {
            Fault(FSM_FAULT_FILL_TIMEOUT, now);
            return;
        }
        if (!s_valve_started) {
            s_base = FLOW_GetPulseCount(); /* 包含开阀后自然进水 */
            VALVE_Open(now);
            s_valve_started = 1U;
            s_state_ms = now;
            elapsed = 0U;
        }
        if (!VALVE_IsOpen()) {
            Fault(FSM_FAULT_INTERLOCK, now);
            return;
        }
        if ((float)(FLOW_GetPulseCount() - s_base) >=
            FSM_FILL_TARGET_LITER * FLOW_PULSES_PER_LITER) {
            SafeShutdown(now);
            EnterState(FSM_STATE_SETTLE, now);
            return;
        }
        /* 仅有软件输出状态，没有机械阀位反馈 */
        if (elapsed < VALVE_PULL_IN_MS) { return; }
    } else {
        VALVE_Close(now);
        if (!AUTO_DRAIN_VERIFIED) {
            Fault(FSM_FAULT_DRAIN_DISABLED, now);
            return;
        }
        if (elapsed >= FSM_DRAIN_MS) {
            SafeShutdown(now);
            EnterState(FSM_STATE_DONE, now);
            return;
        }
    }
    if (!PUMP_IsOn()) {
        s_window_ms = s_last_flow_ms = now;
        s_seen = s_window_count = FLOW_GetPulseCount();
        PUMP_On(now);
        if (!PUMP_IsOn()) { Fault(FSM_FAULT_INTERLOCK, now); }
        return;
    }
    WatchFlow(now);
}

static void RunCheck(uint32_t now)
{
    if (now - s_state_ms >= FSM_CHECK_TIMEOUT_MS) {
        Fault(FSM_FAULT_CHECK_TIMEOUT, now);
        return;
    }
    if (now - s_check_ms < FSM_CHECK_INTERVAL_MS ||
        TURB_SampleTime() == s_sample_ms) { return; }
    s_sample_ms = TURB_SampleTime();
    s_check_ms = now;
    /* 须标定确认清水 AO 更高，斜率不能替代绝对阈值。 */
    float ao = TURB_GetAoMv();
    if (ao >= FSM_AO_CLEAR_TH_MV) {
        if (++s_confirm_cnt >= FSM_CONFIRM_COUNT) {
            s_clean_result = 1U;
            SafeShutdown(now);
            EnterState(FSM_STATE_DONE, now);
        }
    } else {
        s_confirm_cnt = 0U;
        if (ao < FSM_AO_DIRTY_TH_MV) {
            if (AUTO_DRAIN_VERIFIED) { EnterState(FSM_STATE_DRAIN, now); }
            else { Fault(FSM_FAULT_DRAIN_DISABLED, now); }
        }
    }
}

void APP_Update(uint32_t now_ms)
{
    PUMP_Update(now_ms);
    VALVE_Update(now_ms);
    if (PUMP_TimedOut()) { Fault(FSM_FAULT_PUMP_TIMEOUT, now_ms); }
    if (VALVE_IsTimedOut()) { Fault(FSM_FAULT_VALVE_TIMEOUT, now_ms); }
    FLOW_Update(now_ms);
    TURB_Update(now_ms);
    if (!TURB_Valid()) { Fault(FSM_FAULT_ADC, now_ms); }

    switch (s_state) {
    case FSM_STATE_FILL: RunWater(now_ms, 1U); break;
    case FSM_STATE_DRAIN: RunWater(now_ms, 0U); break;
    case FSM_STATE_SETTLE:
        SafeShutdown(now_ms);
        if (now_ms - s_state_ms >= FSM_SETTLE_MS) {
            s_check_ms = now_ms;
            s_sample_ms = TURB_SampleTime();
            EnterState(FSM_STATE_CHECK, now_ms);
        }
        break;
    case FSM_STATE_CHECK: RunCheck(now_ms); break;
    case FSM_STATE_DONE:
    case FSM_STATE_FAULT:
    case FSM_STATE_IDLE:
        SafeShutdown(now_ms);
        break;
    default: Fault(FSM_FAULT_STATE, now_ms); break;
    }
    s_snap.adc_valid = TURB_Valid();
    /* 统一快照，便于上位机 CSV / OLED 输出 */
    s_snap.state = s_state;
    s_snap.fault = s_fault;
    s_snap.clean_result = s_clean_result;
    s_snap.ao_mv = TURB_GetAoMv();
    s_snap.rate_mv_s = TURB_GetRateMvPerSec();
    s_snap.flow_lpm = FLOW_GetLpm();
    s_snap.total_liter = FLOW_GetTotalLiter();
    s_snap.pump_on = PUMP_IsOn();
    s_snap.valve_on = VALVE_IsOpen();
}

AppState_t APP_GetState(void)      { return s_state; }
AppSnapshot_t APP_GetSnapshot(void) { return s_snap; }
