#ifndef __APP_CONFIG_H
#define __APP_CONFIG_H

#include <stdint.h>

/* ============================================================================
 * 集中参数配置 —— 全部引脚、标定、时序、阈值都在此修改
 * 目标芯片：STM32F103C8T6（8 MHz HSE × 9，BSP 独占时钟初始化）
 * 编译风格：裸机寄存器访问，无 HAL / StdPeriph 依赖，可直接并入既有工程
 * ============================================================================ */

/* ---------- 1. 时钟与调度 ---------- */
#define APP_HCLK_HZ                 72000000UL   /* 固定配置，不可单独修改 */
#define APP_TICK_HZ                 1000U        /* SysTick 1 ms */

/* ---------- 2. 引脚分配（严禁改动 PA13/PA14 = SWDIO/SWCLK） ---------- */
/* 浊度：AZDM01 AO 经 15k/15k 分压 -> PA0 (ADC1_IN0) */
#define TURB_ADC_CHANNEL            0U
#define TURB_VOLTAGE_DIVIDER        2.0f         /* AO = PA0 电压 × 2 */
#define TURB_ADC_VREF_MV            3300.0f      /* VDDA = 3.3 V */

/* 流量计：PA6 脉冲输入（EXTI6 上升沿）
 * 注意：PA6 非 5 V 容忍；上板前必须实测高电平，未确认禁止接 PA6！5V 推挽必须分压或电平转换。
 * 注意：原方案文档 PA6 为 SPI1_MISO，本工程已占用为流量计，SD 卡需另选引脚。 */
#define FLOW_EXTI_LINE              6U
#define FLOW_PULSES_PER_LITER       450.0f       /* YF-S201：450 脉冲 / L */
#define FLOW_MIN_PULSE_WIDTH_MS     1U           /* <1 ms 脉冲视为干扰丢弃 */
#define FLOW_SETTLE_MS              1000U        /* 1 s 结算一次流速 */

/* 电磁阀：PB9 -> ULN2003A IN2（高电平吸合；IN1 已损坏 14 Ω，禁止使用）
 * ULN2003A 为低边灌电流：IN2=1 -> B(OUT2) 拉低 -> 线圈得电 */
#define VALVE_GPIO_PORT_B           (1U)
#define VALVE_PIN                   9U           /* PB9 */
#define VALVE_ACTIVE_LEVEL          1U           /* 高电平吸合 */

/* 水泵：PB8 -> WAAX N-MOSFET V1.4 IO（高电平开泵） */
#define PUMP_GPIO_PORT_B            (1U)
#define PUMP_PIN                    8U           /* PB8 */
#define PUMP_ACTIVE_LEVEL           1U           /* 高电平开泵 */

/* ---------- 3. 滤波与采样参数 ---------- */
#define TURB_SAMPLE_INTERVAL_MS     100U         /* 每 100 ms 采一组 */
#define TURB_MEDIAN_SIZE            5U           /* 中值滤波窗口（奇数） */
#define TURB_AVG_SIZE               10U          /* 滑动平均窗口（1 s） */
#define TURB_RATE_WINDOW_MS         10000U       /* 变化率计算窗口 10 s */

/* ---------- 4. 联动状态机参数（按标定结果调整） ---------- */
/* 清水实测参考：PA0 ≈ 1.71~1.80 V -> AO ≈ 3.43~3.61 V；
 * 以下阈值仅为框架占位，必须完成清水/浑水对比和标定后再定稿。 */
#define FSM_AO_CLEAN_REF_MV         3500.0f      /* 清水 AO 参考值 */
#define FSM_AO_DIRTY_TH_MV          2600.0f      /* 低于此值判为"仍浑浊" */
#define FSM_AO_CLEAR_TH_MV          3100.0f      /* 高于此值判为"已干净" */
#define FSM_TURB_RATE_CLEAR_MV_S    (-15.0f)     /* 旧占位，仅保留兼容，不参与判清 */
#define FSM_CONFIRM_COUNT           3U           /* 连续满足次数才确认 */

#define FSM_FILL_TARGET_LITER       2.0f         /* 注水目标流量 */
#define FSM_FILL_TIMEOUT_MS         30000U       /* 注水总超时 */
#define FSM_NOFLOW_TIMEOUT_MS       5000U        /* 无流量超时 -> FAULT */
#define FSM_SETTLE_MS               2000U        /* 停流后等待水面稳定 */
#define FSM_CHECK_INTERVAL_MS       1000U        /* 判定周期 */
#define FSM_CHECK_TIMEOUT_MS        60000U       /* 判定超时 */
#define FSM_DRAIN_MS                15000U       /* 排水时长 */
#define FSM_ACTUATOR_MIN_OFF_MS     500U         /* 执行器最小关断时间（防抖/保护） */
#define FSM_VALVE_MAX_ON_MS         60000U       /* 电磁阀单次最长通电（防线圈过热） */

/* 安全许可默认关闭。软件不能防过压！确认电平和计量后才可开放 PA6 中断。
 * 排水另须确认关阀时水路畅通、同一流量计覆盖排水并已灌泵。
 * 新增参数均为开发占位，须实物标定及温升测试。 */
#define FLOW_INPUT_VERIFIED       0U
#define AUTO_DRAIN_VERIFIED       0U
#define TURB_DIRECTION_VERIFIED   0U  /* 确认清水 AO 更高及阈值后启用 */
#define VALVE_PULL_IN_MS          300U
#define VALVE_COOL_MS             30000U
#define VALVE_BUDGET_MS           30000U /* 累计通电额度 */
#define VALVE_RECOVERY_RATIO      2U     /* 断电多少 ms 恢复 1 ms */
#define PUMP_MAX_ON_MS            30000U
#define FLOW_WATCH_MS             1000U
#define FLOW_MIN_PULSES           3U
#define BSP_WAIT_LIMIT            2000000UL
#define ADC_WAIT_LIMIT            10000UL
#define IWDG_RELOAD               624U /* 分频 64，LSI 40kHz 时约 1s */

/* ---------- 5. 并入既有工程时的中断开关 ----------
 * 若既有工程已有 SysTick_Handler / EXTI9_5_IRQHandler，
 * 把这两个宏改为 0，并在既有中断里分别调用 BSP_Tick1ms() / BSP_OnFlowPulse()。 */
#define APP_USE_OWN_SYSTICK_HANDLER 1
#define APP_USE_OWN_EXTI_HANDLER    1

#endif /* __APP_CONFIG_H */
