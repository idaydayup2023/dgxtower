#pragma once
#include <stdbool.h>
#include <stdint.h>
void tower_fan_init(void);
void tower_fan_tick(bool fresh, int32_t temp_c);
void tower_fan_failsafe(void);
void tower_fan_maintenance(bool enabled);
bool tower_fan_fault(void);
unsigned tower_fan_percent(void);
bool tower_fan_configure(const char *value);
void tower_fan_summary(char *buf, unsigned len);
