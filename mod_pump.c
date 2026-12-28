#include "mod_pump.h"
#include "bsp.h"
#include "app_config.h"

static uint32_t s_start;
static uint8_t s_timeout;
static uint8_t  s_is_on = 0U;
static uint32_t s_last_off_ms = 0U;

void PUMP_Init(void)
{
    s_is_on = 0U;
    s_last_off_ms = BSP_GetTickMs();
    BSP_PumpWrite(0U);
}

void PUMP_On(uint32_t now_ms)
{
    if (!s_timeout && !s_is_on && ((now_ms - s_last_off_ms) >= FSM_ACTUATOR_MIN_OFF_MS)) {
        s_is_on = 1U;
        s_start = now_ms;
        BSP_PumpWrite(PUMP_ACTIVE_LEVEL);
    }
}

void PUMP_Off(uint32_t now_ms)
{
    if (s_is_on) {
        s_is_on = 0U;
        s_last_off_ms = now_ms;
        BSP_PumpWrite(0U);
    }
}

void PUMP_Update(uint32_t now_ms)
{
    if (s_is_on && now_ms - s_start >= PUMP_MAX_ON_MS) {
        PUMP_Off(now_ms);
        s_timeout = 1U;
    }
}

uint8_t PUMP_TimedOut(void) { return s_timeout; }
void PUMP_ResetFault(void) { if (!s_is_on) { s_timeout = 0U; } }
uint8_t PUMP_IsOn(void) { return s_is_on; }
