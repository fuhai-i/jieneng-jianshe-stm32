#include "bsp.h"
#include "app_config.h"
#include "mod_flow.h"

/* ============================ 寄存器地址 ============================ */
#define REG32(a)   (*(volatile uint32_t *)(a))

#define RCC_APB2ENR   REG32(0x40021018U)
#define RCC_APB1ENR   REG32(0x4002101CU)
#define AFIO_EXTICR2  REG32(0x4001000CU)   /* EXTI4..7 端口选择 */
#define EXTI_IMR      REG32(0x40010400U)
#define EXTI_RTSR     REG32(0x40010408U)
#define EXTI_PR       REG32(0x40010414U)
#define NVIC_ISER0    REG32(0xE000E100U)

#define GPIOA_CRL     REG32(0x40010800U)
#define GPIOA_CRH     REG32(0x40010804U)
#define GPIOA_IDR     REG32(0x40010808U)
#define GPIOA_ODR     REG32(0x4001080CU)
#define GPIOB_CRL     REG32(0x40010C00U)
#define GPIOB_CRH     REG32(0x40010C04U)
#define GPIOB_ODR     REG32(0x40010C0CU)

#define ADC1_SR       REG32(0x40012400U)
#define ADC1_CR1      REG32(0x40012404U)
#define ADC1_CR2      REG32(0x40012408U)
#define ADC1_SMPR2    REG32(0x40012410U)
#define ADC1_SQR1     REG32(0x4001242CU)
#define ADC1_SQR3     REG32(0x40012434U)
#define ADC1_DR       REG32(0x4001244CU)

#define SYSTICK_CSR   REG32(0xE000E010U)
#define SYSTICK_RVR   REG32(0xE000E014U)
#define SYSTICK_CVR   REG32(0xE000E018U)

#define ADC_EOC_FLAG  (1UL << 1)
#define ADC_ADON      (1UL << 0)
#define ADC_SWSTART   (1UL << 22)

#define RCC_APB2_AFIOEN  (1UL << 0)
#define RCC_APB2_IOPAEN  (1UL << 2)
#define RCC_APB2_IOPBEN  (1UL << 3)
#define RCC_APB2_ADC1EN  (1UL << 9)

#define RCC_CR      REG32(0x40021000U)
#define RCC_CFGR    REG32(0x40021004U)
#define FLASH_ACR   REG32(0x40022000U)
#define IWDG_KR     REG32(0x40003000U)
#define IWDG_PR     REG32(0x40003004U)
#define IWDG_RLR    REG32(0x40003008U)
#define IWDG_SR     REG32(0x4000300CU)
#define GPIOB_BSRR  REG32(0x40010C10U)
#define EXTI_FTSR   REG32(0x4001040CU)
static uint8_t s_adc_valid;

static uint8_t WaitBits(volatile uint32_t *reg, uint32_t mask, uint32_t value)
{
    for (uint32_t i = 0; i < BSP_WAIT_LIMIT; ++i) {
        if ((*reg & mask) == value) { return 1U; }
    }
    return 0U;
}

static uint8_t SelectHSI(void)
{
    RCC_CR |= 1U;
    if (!WaitBits(&RCC_CR, 2U, 2U)) { return 0U; }
    RCC_CFGR &= ~3UL;
    return WaitBits(&RCC_CFGR, 12U, 0U);
}

static void FailSafe(void)
{
    GPIOB_BSRR = ((1UL << PUMP_PIN) | (1UL << VALVE_PIN)) << 16;
    (void)SelectHSI(); /* 无外部晶振也禁止用错误节拍继续运行 */
    for (;;) { /* 停止喂狗，等待复位 */ }
}

void HardFault_Handler(void) { FailSafe(); }
void NMI_Handler(void) { FailSafe(); }

void BSP_FeedWatchdog(void) { IWDG_KR = 0xAAAAU; }

static void ClockInit(void)
{
    IWDG_KR = 0xCCCCU;
    IWDG_KR = 0x5555U;
    IWDG_PR = 4U;
    IWDG_RLR = IWDG_RELOAD;
    if (!WaitBits(&IWDG_SR, 3U, 0U)) { FailSafe(); }
    BSP_FeedWatchdog();

    if (!SelectHSI()) { FailSafe(); }
    RCC_CR &= ~(1UL << 24);
    if (!WaitBits(&RCC_CR, 1UL << 25, 0U)) { FailSafe(); }
    FLASH_ACR = (1UL << 4) | 2U; /* 预取、2 等待周期 */
    RCC_CR |= 1UL << 16;
    if (!WaitBits(&RCC_CR, 1UL << 17, 1UL << 17)) { FailSafe(); }
    /* HSE 8 MHz 直入 PLL ×9，AHB /1，APB1 /2，APB2 /1，ADC /6 */
    const uint32_t cfg = (7UL << 18) | (1UL << 16) | (2UL << 14) | (4UL << 8);
    RCC_CFGR = cfg;
    RCC_CR |= 1UL << 24;
    if (!WaitBits(&RCC_CR, 1UL << 25, 1UL << 25)) { FailSafe(); }
    RCC_CFGR = cfg | 2U;
    if (!WaitBits(&RCC_CFGR, 0x003FFFFFU, cfg | 10U)) { FailSafe(); }
    RCC_CR |= 1UL << 19; /* CSS，运行中 HSE 失效进入 NMI */
}

static volatile uint32_t s_tick_ms = 0U;

/* ---------- 1 ms 系统节拍 ---------- */
void BSP_Tick1ms(void)
{
    s_tick_ms++;
}

uint32_t BSP_GetTickMs(void)
{
    return s_tick_ms;
}

/* ---------- GPIO / ADC / EXTI 初始化 ----------
 * 只动 PA0、PA6、PB8、PB9；PA13/PA14 保持原样，SWD 不受影响。 */
void BSP_Init(void)
{
    uint32_t tmp;

    /* 开启 AFIO、GPIOA、GPIOB、ADC1 时钟；不关闭既有工程已开的外设时钟 */
    RCC_APB2ENR |= (RCC_APB2_AFIOEN | RCC_APB2_IOPAEN |
                    RCC_APB2_IOPBEN | RCC_APB2_ADC1EN);

    /* PA0 = 模拟输入（CNF=00, MODE=00 -> 0x0） */
    GPIOA_CRL &= ~0x0000000FUL;

    /* PA6 非5V容忍！上板前必须实测高电平，未确认禁止接 PA6。
     * 5V 推挽必须分压或电平转换，软件开关不能防过压。 */
    GPIOA_ODR |= 1UL << FLOW_EXTI_LINE;
    /* PA6 = 上拉输入（CNF=10, MODE=00 -> 0x8），接收流量计脉冲 */
    tmp = GPIOA_CRL & ~(0xFUL << 24);
    tmp |= (0x8UL << 24);
    GPIOA_CRL = tmp;

    /* PB8、PB9 = 推挽输出 10 MHz（CNF=00, MODE=01 -> 0x1）
     * 初始化输出低电平：水泵与电磁阀默认关断，避免上电误动作 */
    GPIOB_ODR &= ~((1UL << PUMP_PIN) | (1UL << VALVE_PIN));
    tmp = GPIOB_CRH & ~0x000000FFUL;
    tmp |= (0x1UL << ((PUMP_PIN - 8U) * 4U)) |
           (0x1UL << ((VALVE_PIN - 8U) * 4U));
    GPIOB_CRH = tmp;

    SYSTICK_CSR = 0U;
    ClockInit();
    /* ADC1：单次转换、单通道、软件触发、239.5 采样周期（浊度分压输出阻抗偏高） */
    ADC1_CR1 = 0UL;
    ADC1_CR2 = 0UL;                        /* 先断电，再上电 ADON */
    ADC1_SMPR2 = (ADC1_SMPR2 & ~(0x7UL << (TURB_ADC_CHANNEL * 3U))) |
                 (0x7UL << (TURB_ADC_CHANNEL * 3U));  /* 0x7 = 239.5 cycles */
    ADC1_SQR1 = 0UL;                       /* 序列长度 = 1 */
    ADC1_SQR3 = TURB_ADC_CHANNEL;          /* SQ1 = PA0 */
    ADC1_CR2 |= ADC_ADON;
    /* 首次 ADON 后需短暂稳定；用 1 ms 节拍等待即可，此处插入简单延时 */
    for (volatile uint32_t i = 0UL; i < 200UL; i++) { (void)0; }

    ADC1_CR2 |= 1UL << 3;
    if (!WaitBits(&ADC1_CR2, 8U, 0U)) { FailSafe(); }
    ADC1_CR2 |= 1UL << 2;
    if (!WaitBits(&ADC1_CR2, 4U, 0U)) { FailSafe(); }
    ADC1_CR2 = ADC_ADON | (7UL << 17) | (1UL << 20);
    EXTI_IMR &= ~(1UL << FLOW_EXTI_LINE);
    EXTI_FTSR &= ~(1UL << FLOW_EXTI_LINE);
    *(volatile uint8_t *)0xE000ED23U = 0x20U; /* SysTick */
    *(volatile uint8_t *)0xE000E417U = 0x60U; /* IRQ23 */
    /* EXTI6 <- PA6（AFIO_EXTICR2 的 EXTI6 字段 = bits[11:8]，0 = PA） */
    AFIO_EXTICR2 &= ~(0xFUL << 8);
    EXTI_RTSR |= (1UL << FLOW_EXTI_LINE);  /* 上升沿触发 */
    /* SysTick -> 1 ms 中断（时钟源 = HCLK） */
    SYSTICK_CVR = 0UL;
    SYSTICK_RVR = (APP_HCLK_HZ / APP_TICK_HZ) - 1UL;
    SYSTICK_CSR = (1UL << 2) | (1UL << 1) | (1UL << 0); /* CLKSOURCE|TICKINT|ENABLE */
}

void BSP_EnableFlow(void)
{
    if (FLOW_INPUT_VERIFIED) {
        EXTI_PR = 1UL << FLOW_EXTI_LINE;
        NVIC_ISER0 = 1UL << 23;
        EXTI_IMR |= 1UL << FLOW_EXTI_LINE;
    }
}

uint8_t BSP_ADC_Valid(void) { return s_adc_valid; }

/* ---------- ADC1 采样 PA0 ---------- */
uint16_t BSP_ADC_ReadPA0(void)
{
    uint32_t timeout = ADC_WAIT_LIMIT;
    s_adc_valid = 0U;

    ADC1_SR &= ~ADC_EOC_FLAG;              /* 清 EOC */
    ADC1_CR2 |= ADC_SWSTART;               /* 启动一次转换 */
    while (((ADC1_SR & ADC_EOC_FLAG) == 0UL) && (timeout > 0UL)) {
        timeout--;
    }
    if (timeout == 0UL) {
        return 0U;                         /* 超时返回 0，由上层滤波/异常逻辑处理 */
    }
    s_adc_valid = 1U;
    return (uint16_t)(ADC1_DR & 0x0FFFUL);
}

/* ---------- 执行器底层输出 ---------- */
void BSP_PumpWrite(uint8_t on)
{
    GPIOB_BSRR = 1UL << (PUMP_PIN + (on ? 0U : 16U));
}

void BSP_ValveWrite(uint8_t on)
{
    GPIOB_BSRR = 1UL << (VALVE_PIN + (on ? 0U : 16U));
}

/* 流量计脉冲中断入口：把时间戳交给流量模块做去抖与计数 */
void BSP_OnFlowPulse(void)
{
    FLOW_OnPulseISR(BSP_GetTickMs());
}

/* ---------- 中断服务函数 ----------
 * 并入既有工程时若已存在同名函数，把 app_config.h 中对应开关置 0，
 * 并在既有中断里调用 BSP_Tick1ms() / BSP_OnFlowPulse()。 */
#if APP_USE_OWN_SYSTICK_HANDLER
void SysTick_Handler(void)
{
    BSP_Tick1ms();
}
#endif

#if APP_USE_OWN_EXTI_HANDLER
void EXTI9_5_IRQHandler(void)
{
    if ((EXTI_PR & (1UL << FLOW_EXTI_LINE)) != 0UL) {
        EXTI_PR = (1UL << FLOW_EXTI_LINE); /* 写 1 清标志 */
        BSP_OnFlowPulse();
    }
}
#endif
