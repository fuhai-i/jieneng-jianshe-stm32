#include "mod_turbidity.h"
#include "bsp.h"
#include "app_config.h"

/* 采样值先做 5 点中值去毛刺，再进 10 点滑动平均（约 1 s 窗口） */
static uint16_t s_raw[TURB_MEDIAN_SIZE];
static float    s_avg_buf[TURB_AVG_SIZE];
static uint8_t  s_avg_idx = 0U;
static uint8_t  s_avg_cnt = 0U;
static uint32_t s_last_sample_ms = 0U;

static float    s_pa0_mv = 0.0f;
static float    s_ao_mv = 0.0f;
static float    s_rate_mv_s = 0.0f;
static uint16_t s_last_raw = 0U;

/* 变化率用 10 s 窗口首尾差近似；也能在标定时暴露给算法同学 */
typedef struct {
    uint32_t t_ms;
    float    ao_mv;
} TurbHistory;
#define TURB_RATE_BUF_SIZE (1U + TURB_RATE_WINDOW_MS / TURB_SAMPLE_INTERVAL_MS)
_Static_assert(TURB_RATE_BUF_SIZE <= 255U, "history too large");
static uint8_t s_valid;
uint8_t TURB_Valid(void) { return s_valid; }
uint32_t TURB_SampleTime(void) { return s_last_sample_ms; }
static TurbHistory s_hist[TURB_RATE_BUF_SIZE];
static uint8_t s_hist_idx = 0U;
static uint8_t s_hist_cnt = 0U;

static uint16_t Median5(uint16_t *a, uint8_t n)
{
    uint16_t t;
    uint8_t i, j;

    /* 插入排序（n 很小，无需额外数组） */
    for (i = 1U; i < n; i++) {
        t = a[i];
        j = i;
        while ((j > 0U) && (a[j - 1U] > t)) {
            a[j] = a[j - 1U];
            j--;
        }
        a[j] = t;
    }
    return a[n / 2U];
}

void TURB_Init(void)
{
    uint8_t i;
    for (i = 0U; i < TURB_AVG_SIZE; i++) { s_avg_buf[i] = 0.0f; }
    for (i = 0U; i < TURB_RATE_BUF_SIZE; i++) {
        s_hist[i].t_ms = 0U;
        s_hist[i].ao_mv = 0.0f;
    }
    s_valid = 0U;
    s_avg_idx = 0U;
    s_avg_cnt = 0U;
    s_hist_idx = 0U;
    s_hist_cnt = 0U;
    s_last_sample_ms = BSP_GetTickMs() - TURB_SAMPLE_INTERVAL_MS;
    s_pa0_mv = 0.0f;
    s_ao_mv = 0.0f;
    s_rate_mv_s = 0.0f;
}

void TURB_Update(uint32_t now_ms)
{
    uint8_t i;
    uint16_t med;
    float sum = 0.0f;
    float oldest_ao = 0.0f;
    uint32_t oldest_ms = 0U;
    uint32_t dt;

    if ((now_ms - s_last_sample_ms) < TURB_SAMPLE_INTERVAL_MS) {
        return;
    }
    s_last_sample_ms = now_ms;

    for (i = 0U; i < TURB_MEDIAN_SIZE; i++) {
        s_raw[i] = BSP_ADC_ReadPA0();
        if (!BSP_ADC_Valid() || !s_raw[i] || s_raw[i] >= 4095U) {
            s_valid = 0U;
            s_avg_cnt = s_avg_idx = s_hist_cnt = s_hist_idx = 0U;
            s_rate_mv_s = 0.0f;
            return;
        }
    }
    s_valid = 1U;
    med = Median5(s_raw, TURB_MEDIAN_SIZE);
    s_last_raw = med;

    /* 12 位 ADC -> mV；再按 15k/15k 分压反推 AO 端电压 */
    s_pa0_mv = ((float)med / 4095.0f) * TURB_ADC_VREF_MV;
    s_avg_buf[s_avg_idx] = s_pa0_mv;
    s_avg_idx = (uint8_t)((s_avg_idx + 1U) % TURB_AVG_SIZE);
    if (s_avg_cnt < TURB_AVG_SIZE) { s_avg_cnt++; }

    for (i = 0U; i < s_avg_cnt; i++) { sum += s_avg_buf[i]; }
    s_pa0_mv = sum / (float)s_avg_cnt;
    s_ao_mv = s_pa0_mv * TURB_VOLTAGE_DIVIDER;

    /* 变化率历史：采样足够后按 10 s 窗口估算斜率 */
    s_hist[s_hist_idx].t_ms = now_ms;
    s_hist[s_hist_idx].ao_mv = s_ao_mv;
    s_hist_idx = (uint8_t)((s_hist_idx + 1U) % TURB_RATE_BUF_SIZE);
    if (s_hist_cnt < TURB_RATE_BUF_SIZE) { s_hist_cnt++; }

    if (s_hist_cnt >= TURB_RATE_BUF_SIZE) {
        oldest_ms = s_hist[s_hist_idx].t_ms;   /* 环形缓冲下一格即最旧项 */
        oldest_ao = s_hist[s_hist_idx].ao_mv;
        dt = now_ms - oldest_ms;
        s_rate_mv_s = 0.0f;
        if ((dt >= TURB_RATE_WINDOW_MS) && (dt <= (TURB_RATE_WINDOW_MS + TURB_SAMPLE_INTERVAL_MS * 2U))) {
            s_rate_mv_s = ((s_ao_mv - oldest_ao) * 1000.0f) / (float)dt;
        }
    }
}

float TURB_GetAoMv(void)          { return s_ao_mv; }
float TURB_GetPa0Mv(void)         { return s_pa0_mv; }
float TURB_GetRateMvPerSec(void)  { return s_rate_mv_s; }
uint16_t TURB_GetRawAdc(void)     { return s_last_raw; }
