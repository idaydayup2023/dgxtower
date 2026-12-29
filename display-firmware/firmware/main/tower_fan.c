#include "tower_fan.h"
#include "tower_fan_policy.h"
#include "board.h"
#ifdef BOARD_TOWER_FAN
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "spark_data.h"
#include "settings.h"
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
#include "nvs.h"
#define PWM_GPIO GPIO_NUM_18
#define PWM_MODE LEDC_LOW_SPEED_MODE
#define PWM_TIMER LEDC_TIMER_2
#define PWM_CHANNEL LEDC_CHANNEL_2
static tower_fan_config_t cfg;
static tc_state_t state;
static uint32_t boot_ms;
static bool boot_done=false;
static _Atomic bool hw_ok=false, config_ok=false, maintenance=false;
static _Atomic unsigned duty=100;
static const char *TAG="tower_fan";
static void release_gate(void) {
    ledc_stop(PWM_MODE,PWM_CHANNEL,0);
    gpio_reset_pin(PWM_GPIO);
    gpio_set_direction(PWM_GPIO,GPIO_MODE_OUTPUT);
    gpio_set_level(PWM_GPIO,0);
    gpio_set_pull_mode(PWM_GPIO,GPIO_PULLDOWN_ONLY);
    duty=100;
}
void tower_fan_init(void) {
    // An external pull-down on the transistor gate holds full speed during reset and brownout.
    gpio_reset_pin(PWM_GPIO);
    gpio_set_level(PWM_GPIO,0);
    gpio_set_direction(PWM_GPIO,GPIO_MODE_OUTPUT);
    gpio_set_pull_mode(PWM_GPIO,GPIO_PULLDOWN_ONLY);
    char raw[64];
    size_t size=sizeof(raw);
    nvs_handle_t h;
    esp_err_t err=nvs_open("sparkesp32",NVS_READONLY,&h);
    if (err==ESP_OK) {err=nvs_get_str(h,"tower_fan",raw,&size);nvs_close(h);}
    if (err==ESP_ERR_NVS_NOT_FOUND) config_ok=tower_fan_parse("60,80,3,30,100,5",&cfg);
    else config_ok=err==ESP_OK && tower_fan_parse(raw,&cfg);
    if (!config_ok) tower_fan_defaults(&cfg);
    boot_ms=spark_now_ms();
    ledc_timer_config_t timer={.speed_mode=PWM_MODE,.timer_num=PWM_TIMER,.duty_resolution=LEDC_TIMER_10_BIT,
        .freq_hz=25000,.clk_cfg=LEDC_USE_PLL_DIV_CLK};
    ledc_channel_config_t channel={.gpio_num=PWM_GPIO,.speed_mode=PWM_MODE,.channel=PWM_CHANNEL,
        .timer_sel=PWM_TIMER,.duty=0,.hpoint=0};
    hw_ok=ledc_timer_config(&timer)==ESP_OK && ledc_channel_config(&channel)==ESP_OK &&
        ledc_get_freq(PWM_MODE,PWM_TIMER)>=21000 && ledc_get_freq(PWM_MODE,PWM_TIMER)<=28000;
    if (!hw_ok) { release_gate(); ESP_LOGE(TAG,"PWM unavailable; released for full fan speed"); }
}
static void apply(unsigned pct) {
    if (!hw_ok) return;
    if (ledc_set_duty_and_update(PWM_MODE,PWM_CHANNEL,tower_fan_gate_duty((uint8_t)pct),0)!=ESP_OK) {
        hw_ok=false;release_gate();ESP_LOGE(TAG,"PWM failed; released for full fan speed");return;
    }
    duty=pct;
}
void tower_fan_tick(bool fresh, int32_t temp_c) {
    if (!boot_done && spark_now_ms()-boot_ms>=(uint32_t)cfg.boot_seconds*1000u) boot_done=true;
    apply(maintenance?100:tower_fan_duty(config_ok?&cfg:NULL,&state,!boot_done,fresh,temp_c));
}
void tower_fan_failsafe(void) { apply(100); }
void tower_fan_maintenance(bool enabled){maintenance=enabled;if(enabled)apply(100);}
bool tower_fan_fault(void) {return !hw_ok || !config_ok;}
unsigned tower_fan_percent(void) {return duty;}
bool tower_fan_configure(const char *value) {
    tower_fan_config_t candidate;
    if (!tower_fan_parse(value,&candidate)) return false;
    tower_fan_failsafe();
    if (settings_set("tower_fan",value)!=ESP_OK) {config_ok=false;return false;}
    cfg=candidate;config_ok=true;state.phase=TC_PHASE_ACTIVE;
    boot_done=false;boot_ms=spark_now_ms();return true;
}
void tower_fan_summary(char *buf,unsigned len) {
    snprintf(buf,len,"duty_cmd=%u pwm_hz=%u gpio=18 target=%d full=%d hyst=%d min=%u max=%u boot_s=%u fault=%d",
        duty,(unsigned)(hw_ok?ledc_get_freq(PWM_MODE,PWM_TIMER):0),cfg.curve.target_c10/10,
        cfg.curve.full_c10/10,cfg.curve.hysteresis_c10/10,cfg.curve.duty_min_pct,cfg.curve.duty_max_pct,
        cfg.boot_seconds,tower_fan_fault());
}
#else
void tower_fan_init(void){}
void tower_fan_tick(bool fresh,int32_t temp_c){(void)fresh;(void)temp_c;}
void tower_fan_failsafe(void){}
void tower_fan_maintenance(bool enabled){(void)enabled;}
bool tower_fan_fault(void){return false;}
unsigned tower_fan_percent(void){return 100;}
bool tower_fan_configure(const char *value){(void)value;return false;}
void tower_fan_summary(char *buf,unsigned len){if(len)buf[0]=0;}
#endif
