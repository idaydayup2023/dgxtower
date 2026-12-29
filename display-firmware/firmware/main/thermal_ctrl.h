/*
 * thermal_ctrl — 纯函数温控算法（无 OS/驱动依赖，可主机单元测试）
 *
 * 策略：分段线性 + 迟滞。
 *   temp <= target            → duty_min（停转/低速）
 *   target < temp < full      → 在 [duty_min, duty_max] 间线性插值
 *   temp >= full              → duty_max
 * 迟滞只在 target 附近生效，避免在阈值附近来回开关：
 *   COLD  相位：温度 ≥ target + hysteresis 才进入 ACTIVE
 *   ACTIVE相位：温度 ≤ target - hysteresis 才回到 COLD
 * 输入无效（无温度数据）时输出 100%——fail-safe 在算法层同样成立。
 *
 * 温度用 0.1°C 定点数（int16_t），避免浮点，结果可复现。
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int16_t target_c10;    /* 目标温度，0.1°C 单位（如 600 = 60.0°C） */
    int16_t full_c10;      /* 全速温度，0.1°C 单位 */
    int16_t hysteresis_c10;/* 迟滞带，0.1°C 单位，>=0 */
    uint8_t duty_min_pct;  /* 低速档，0..100 */
    uint8_t duty_max_pct;  /* 高速档，<=100，必须 >= duty_min_pct */
} tc_config_t;

typedef enum {
    TC_OK = 0,
    TC_E_RANGE,   /* 字段越界 */
    TC_E_ORDER,   /* target >= full 或 duty_min > duty_max 等顺序错误 */
} tc_err_t;

typedef enum {
    TC_PHASE_COLD = 0,   /* 低温：duty_min */
    TC_PHASE_ACTIVE,     /* 升温中：线性区 */
} tc_phase_t;

typedef struct {
    tc_phase_t phase;
} tc_state_t;

/* 合法温度范围（0.1°C）：低于 TC_TEMP_MIN 或高于 TC_TEMP_MAX 视为无效传感值 */
#define TC_TEMP_MIN_C10 (-100)   /* -10.0°C */
#define TC_TEMP_MAX_C10 (1500)   /* 150.0°C */

#define TC_FAILSAFE_DUTY_PCT 100u

/** 校验配置（启动时和 cfg set 时调用）。返回 TC_OK 表示可用。 */
tc_err_t tc_validate_config(const tc_config_t *cfg);

/** 用出厂/Kconfig 默认值填充配置。 */
void tc_config_default(tc_config_t *cfg);

/** 纯映射：给定温度求线性区占空比（不含迟滞、不校验范围）。 */
uint8_t tc_duty_for_temp(const tc_config_t *cfg, int16_t temp_c10);

/**
 * 单步控制（每控制周期调用一次）。
 * @param temp_valid 温度数据是否有效（新鲜且可信）
 * @param temp_c10   温度（0.1°C），temp_valid==false 时忽略
 * @return 目标占空比百分比。temp_valid==false 返回 100（fail-safe）。
 */
uint8_t tc_step(const tc_config_t *cfg, tc_state_t *state, bool temp_valid, int16_t temp_c10);

/** 温度是否可信（范围检查），供调用方复用同一标准。 */
bool tc_temp_in_range(int16_t temp_c10);

/**
 * sparkDash /metrics（Prometheus 文本 0.0.4）舰队最高温度解析——纯函数，host 可测。
 * 只消费 sparkdash_cpu_temperature_celsius{...} 与 sparkdash_gpu_temperature_celsius{...}
 * 两族样本；有效性复用 tc_temp_in_range() 且要求 >0°C（0 是采集端「无传感器」
 * 哨兵）。sparkDash 无聚合端点，规则 = 拉全部设备温度、在此取 max。
 */
typedef struct {
    bool    saw_metric;   /* 见到过任意 sparkdash_* 数据行（响应真实性证据） */
    bool    have_max;     /* 至少一条有效温度 */
    int16_t max_c10;      /* 有效温度最大值，0.1°C */
} tc_fleet_max_t;

void tc_fleet_max_init(tc_fleet_max_t *a);

/**
 * 喂入一行（不含换行符）。返回 true 表示该行是有效温度行并已参与取 max。
 * 注释行(#)、其他族、越界/0°C/不可解析的值都被安全忽略。
 */
bool tc_fleet_max_feed_line(tc_fleet_max_t *a, const char *line, size_t len);

#ifdef __cplusplus
}
#endif
