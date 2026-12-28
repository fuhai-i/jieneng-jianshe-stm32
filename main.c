#include "app_config.h"
#include "bsp.h"
#include "mod_flow.h"
#include "mod_turbidity.h"
#include "mod_valve.h"
#include "mod_pump.h"
#include "app_fsm.h"

/* ============================================================================
 * 三模块联动工程框架入口（仅代码框架，未烧录）
 *
 * 接线核对（PA13/PA14 = SWD 保持不动）：
 *   PA0  <- AZDM01 AO 经 15k/15k 分压（ADC1_IN0）
 *   PA6  <- 流量计脉冲（EXTI6 上升沿；注意 <=3.3 V）
 *   PB9  -> ULN2003A IN2 -> B(OUT2) -> 电磁阀黑线（IN1 损坏废弃）
 *   PB8  -> WAAX N-MOSFET IO -> 水泵驱动
 *
 * BSP 独占 RCC、SysTick 和 IWDG，合并旧工程须统一初始化；
 * 若既有工程已有 SysTick_Handler / EXTI9_5_IRQHandler，
 * 将 app_config.h 的两个中断开关置 0，并在既有中断中调用
 * BSP_Tick1ms() / BSP_OnFlowPulse()。
 * ============================================================================ */

int main(void)
{
    BSP_Init();
    FLOW_Init();
    TURB_Init();
    VALVE_Init();
    PUMP_Init();
    APP_Init();
    BSP_EnableFlow();

    /* 默认 IDLE。仅在确认灌泵、水源及安全许可后，由主循环处理人工命令
     * 调用 APP_Start()。复位后禁止自动重启，ISR 只提交命令。 */
    uint32_t last = BSP_GetTickMs();
    for (;;) {
        uint32_t now = BSP_GetTickMs();
        APP_Update(now);
        if (now != last) {
            BSP_FeedWatchdog();
            last = now;
        }
    }
}
