#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef enum { PANEL_NORMAL, PANEL_WARNING, PANEL_CRITICAL } panel_level_t;
typedef struct { panel_level_t level; uint32_t since_ms; } panel_alarm_t;
panel_level_t panel_classify(bool fresh, bool ever_fed, bool configured_problem,
                             int32_t temp_c, int32_t queue, bool gpu_stuck, bool fan_fault);
void panel_alarm_set(panel_alarm_t *a, panel_level_t l, uint32_t now);
bool panel_alarm_bright(const panel_alarm_t *a, uint32_t now);
bool panel_alarm_flash(const panel_alarm_t *a, uint32_t now);
