/* thermal_ctrl 实现：见头文件说明。纯 C99（仅 libc：string/stdlib/math）。 */
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "thermal_ctrl.h"

void tc_config_default(tc_config_t *cfg)
{
    cfg->target_c10     = 600;  /* 60.0°C */
    cfg->full_c10       = 800;  /* 80.0°C */
    cfg->hysteresis_c10 = 30;   /* 3.0°C */
    cfg->duty_min_pct   = 30;
    cfg->duty_max_pct   = 100;
}

tc_err_t tc_validate_config(const tc_config_t *cfg)
{
    if (!cfg) return TC_E_RANGE;
    if (cfg->target_c10 < TC_TEMP_MIN_C10 || cfg->target_c10 > TC_TEMP_MAX_C10) return TC_E_RANGE;
    if (cfg->full_c10 < TC_TEMP_MIN_C10 || cfg->full_c10 > TC_TEMP_MAX_C10) return TC_E_RANGE;
    if (cfg->hysteresis_c10 < 0 || cfg->hysteresis_c10 > 500) return TC_E_RANGE;
    if (cfg->duty_min_pct > 100 || cfg->duty_max_pct > 100) return TC_E_RANGE;
    if (cfg->duty_max_pct < cfg->duty_min_pct) return TC_E_ORDER;
    if (cfg->full_c10 <= cfg->target_c10) return TC_E_ORDER;
    /* 迟滞带不能吃掉整个线性区 */
    if (cfg->hysteresis_c10 * 2 >= (cfg->full_c10 - cfg->target_c10)) return TC_E_ORDER;
    return TC_OK;
}

bool tc_temp_in_range(int16_t temp_c10)
{
    return temp_c10 >= TC_TEMP_MIN_C10 && temp_c10 <= TC_TEMP_MAX_C10;
}

uint8_t tc_duty_for_temp(const tc_config_t *cfg, int16_t temp_c10)
{
    if (temp_c10 <= cfg->target_c10) return cfg->duty_min_pct;
    if (temp_c10 >= cfg->full_c10) return cfg->duty_max_pct;
    const int32_t span = (int32_t)cfg->full_c10 - cfg->target_c10;
    const int32_t pos = (int32_t)temp_c10 - cfg->target_c10;
    const int32_t duty_span = (int32_t)cfg->duty_max_pct - cfg->duty_min_pct;
    /* 四舍五入的线性插值 */
    return (uint8_t)(cfg->duty_min_pct + (pos * duty_span + span / 2) / span);
}

uint8_t tc_step(const tc_config_t *cfg, tc_state_t *state, bool temp_valid, int16_t temp_c10)
{
    if (!cfg || !state) return TC_FAILSAFE_DUTY_PCT;
    /* 配置异常也必须转全速，而不是返回旧值 */
    if (tc_validate_config(cfg) != TC_OK) return TC_FAILSAFE_DUTY_PCT;

    if (!temp_valid || !tc_temp_in_range(temp_c10)) {
        return TC_FAILSAFE_DUTY_PCT; /* fail-safe：无有效数据 → 全速 */
    }

    switch (state->phase) {
    case TC_PHASE_COLD:
        if (temp_c10 >= (int16_t)(cfg->target_c10 + cfg->hysteresis_c10)) {
            state->phase = TC_PHASE_ACTIVE; /* 越过升温阈值 */
        }
        break;
    case TC_PHASE_ACTIVE:
        if (temp_c10 <= (int16_t)(cfg->target_c10 - cfg->hysteresis_c10)) {
            state->phase = TC_PHASE_COLD;   /* 回落越过迟滞带才降速 */
        }
        break;
    default:
        state->phase = TC_PHASE_ACTIVE;
        break;
    }

    if (state->phase == TC_PHASE_COLD) return cfg->duty_min_pct;
    return tc_duty_for_temp(cfg, temp_c10);
}

/* ── sparkDash /metrics 舰队最高温度解析（Prometheus 文本） ──────────────── */

static const char FAM_CPU[] = "sparkdash_cpu_temperature_celsius";
static const char FAM_GPU[] = "sparkdash_gpu_temperature_celsius";

void tc_fleet_max_init(tc_fleet_max_t *a)
{
    a->saw_metric = false;
    a->have_max   = false;
    a->max_c10    = 0;
}

/* 行首前缀匹配，且族名后必须紧跟 '{' 或空白（防族名前缀误配） */
static bool family_match(const char *line, size_t len, const char *fam, size_t *consumed)
{
    size_t fl = strlen(fam);
    if (len < fl || memcmp(line, fam, fl) != 0) return false;
    if (len == fl) { *consumed = fl; return true; }
    char nx = line[fl];
    if (nx == '{' || nx == ' ' || nx == '\t') { *consumed = fl; return true; }
    return false;
}

/* 取样本值：优先最后一个 '}' 之后（label 值内可含空格），否则首个空白之后 */
static bool parse_sample_value(const char *line, size_t len, size_t name_end, float *out)
{
    const char *p = NULL;
    for (size_t i = len; i > name_end; i--) {
        if (line[i - 1] == '}') { p = line + i; break; }
    }
    if (!p) {
        p = line + name_end;
        while (p < line + len && (*p == ' ' || *p == '\t')) p++;
    }
    char *end = NULL;
    double v = strtod(p, &end);
    if (!end || end == p) return false;
    /* 值后只允许空白或 prometheus 时间戳（另一段数字）；拒绝 "abc" 之类脏值 */
    while (end < line + len && (*end == ' ' || *end == '\t')) end++;
    if (end < line + len && !(*end >= '0' && *end <= '9') && *end != '.') return false;
    if (!(v > 0.0)) return false;
    if (!(v < 1e6)) return false;
    *out = (float)v;
    (void)name_end;
    return true;
}

bool tc_fleet_max_feed_line(tc_fleet_max_t *a, const char *line, size_t len)
{
    if (!line || len == 0) return false;
    while (len && (line[0] == ' ' || line[0] == '\t')) { line++; len--; }
    if (len == 0 || line[0] == '#') return false;

    if (len >= 10 && memcmp(line, "sparkdash_", 10) == 0) a->saw_metric = true;

    size_t name_end = 0;
    bool is_temp = family_match(line, len, FAM_CPU, &name_end)
                || family_match(line, len, FAM_GPU, &name_end);
    if (!is_temp) return false;

    float v = 0.0f;
    if (!parse_sample_value(line, len, name_end, &v)) return false;

    long c10 = lroundf(v * 10.0f);
    if (c10 < 1 || c10 > 0x7FFF) return false;
    int16_t t10 = (int16_t)c10;
    if (!tc_temp_in_range(t10) || t10 <= 0) return false;   /* 0°C=哨兵，越界=脏值 */

    if (!a->have_max || t10 > a->max_c10) {
        a->max_c10 = t10;
        a->have_max = true;
    }
    return true;
}
