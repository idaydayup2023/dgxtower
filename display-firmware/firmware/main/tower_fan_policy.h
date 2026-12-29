#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "thermal_ctrl.h"
typedef struct { tc_config_t curve; uint16_t boot_seconds; } tower_fan_config_t;
void tower_fan_defaults(tower_fan_config_t *cfg);
bool tower_fan_validate(const tower_fan_config_t *cfg);
uint8_t tower_fan_duty(const tower_fan_config_t *cfg, tc_state_t *state, bool boot_full,
                       bool fresh, int32_t temp_c);
uint32_t tower_fan_gate_duty(uint8_t pct);
bool tower_fan_parse(const char *text, tower_fan_config_t *out);

bool tower_ipv4_valid(const char *ip);
bool tower_url_valid(const char *url);
