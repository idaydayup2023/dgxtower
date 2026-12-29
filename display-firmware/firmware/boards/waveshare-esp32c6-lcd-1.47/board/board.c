// Board bring-up for the Waveshare/Spotpear ESP32-C6-LCD-1.47: SPI bus -> ST7789T
// panel, backlight off until the first frame is on the glass, and the GPIO8 power
// light (Q1 weak hook: colour is driven by the header's one redraw, blink self-ticked).
//
// Pin map source (11-26, route B): vendor Demo package (LEDGER-hashed),
// ESP-IDF/ESP32-C6-LCD-1.47-Test/main/LCD_Driver/ST7789.h:27-29 + Arduino
// Display_ST7789.h:8-14 and main/RGB/RGB.h (led_strip RMT on GPIO8) — Apache-2.0
// (c) Waveshare; see THIRD_PARTY_NOTICES.md. The old S3 1.47-non-B plan (SKU
// 28317) is void (D-1 silk photo 11-26); do not port pins between the two.
// C6 notes: CS@14 and DC@15 land on strapping pads (VDD_SPI, JTAG source) — the
// vendor ships this way (factory precedent); bench D-2 gives them an eyeball.

#include "board.h"
#include "board_lcd.h"
#include "st7789_147.h"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/rmt_tx.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "led_strip.h"

static const char *TAG = "board";

#define PIN_LCD_SCLK  7
#define PIN_LCD_MOSI  6       // shared with the SD slot (1-bit mode, runbook-inactive in v0)
#define PIN_LCD_CS    14      // C6 strapping pad (VDD_SPI): vendor ships it, D-2 eyeballs it
#define PIN_LCD_DC    15      // C6 strapping pad (JTAG source sel): same standing
#define PIN_LCD_RST   21      // real button on the C6 board (RESET exists — unlike the S3 plan)
#define PIN_LCD_BL    22      // LEDC PWM, high = on (vendor ST7789.h: BK_LIGHT_ON_LEVEL 1)
#define PIN_RGB_LED   8       // one WS2812-format LED (vendor RGB.c: led_strip RMT)

#define LCD_HOST      SPI2_HOST   // C6's general-purpose SPI2
#define LCD_PCLK_HZ   (12 * 1000 * 1000)   // vendor-verified bus clock for first bring-up
#define LCD_MAX_XFER  (172 * 40 * 2)        // one LVGL strip (display.c)

static esp_lcd_panel_io_handle_t s_io;
static esp_lcd_panel_handle_t s_panel;

// ---------------------------------------------------------------- backlight (LEDC @48)

#define BL_TIMER     LEDC_TIMER_1
#define BL_CHANNEL   LEDC_CHANNEL_1
#define BL_DUTY_MAX  ((1 << LEDC_TIMER_13_BIT) - 1)
#ifndef BOARD_BL_DUTY
#define BOARD_BL_DUTY  (BL_DUTY_MAX * 75 / 100)   // the vendor demo lights this panel at 75
#endif

void board_backlight(bool on)
{
    ledc_set_duty(LEDC_LOW_SPEED_MODE, BL_CHANNEL, on ? BOARD_BL_DUTY : 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, BL_CHANNEL);
}

static esp_err_t backlight_init(void)
{
    ledc_timer_config_t timer = {
        .duty_resolution = LEDC_TIMER_13_BIT,
        .freq_hz = 5000,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = BL_TIMER,
        .clk_cfg = LEDC_USE_PLL_DIV_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "bl timer");
    ledc_channel_config_t ch = {
        .channel = BL_CHANNEL,
        .duty = 0,
        .gpio_num = PIN_LCD_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_sel = BL_TIMER,
    };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&ch), TAG, "bl channel");
    return ESP_OK;
}

// ---------------------------------------------------------------- power light (Q1)

static led_strip_handle_t s_strip;
static bool s_led_absent;
void board_led_tick(uint32_t elapsed_ms) { (void)elapsed_ms; } // behind panel, intentionally dark
static esp_err_t led_init(void)
{
    led_strip_config_t strip = {
        .strip_gpio_num = PIN_RGB_LED,
        .max_leds = 1,
    };
    led_strip_rmt_config_t rmt = {
        .resolution_hz = 10 * 1000 * 1000,    // the vendor demo's config
        .flags.with_dma = false,
    };
    if (led_strip_new_rmt_device(&strip, &rmt, &s_strip) != ESP_OK) {
        s_strip = NULL;
        s_led_absent = true;
        ESP_LOGW(TAG, "power light unavailable: LED hook bypassed");   // never bricks boot
        return ESP_OK;
    }
    led_strip_clear(s_strip);
    return ESP_OK;
}

// ---------------------------------------------------------------- bring-up

esp_lcd_panel_handle_t board_lcd_panel(void) { return s_panel; }
esp_lcd_panel_io_handle_t board_lcd_io(void) { return s_io; }

esp_err_t board_init(void)
{
    ESP_RETURN_ON_ERROR(backlight_init(), TAG, "backlight");
    board_backlight(false);                   // dark until there's something to show

    spi_bus_config_t bus = {
        .sclk_io_num = PIN_LCD_SCLK,
        .mosi_io_num = PIN_LCD_MOSI,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = LCD_MAX_XFER,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "spi bus");

    esp_lcd_panel_io_spi_config_t io = {
        .dc_gpio_num = PIN_LCD_DC,
        .cs_gpio_num = PIN_LCD_CS,
        .pclk_hz = LCD_PCLK_HZ,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 10,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &io, &s_io),
                        TAG, "panel io");

    st7789_147_config_t panel = {
        .reset_gpio_num = PIN_LCD_RST,
        .bits_per_pixel = 16,
        .x_gap = BOARD_LCD_X_GAP,             // Q4: compile-time, demoshot-calibrated
        .y_gap = BOARD_LCD_Y_GAP,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789_147(s_io, &panel, &s_panel), TAG, "panel");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel), TAG, "reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel), TAG, "init");
    // Upright portrait as the vendor example leaves it: MX set (mirror true,false).
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(s_panel, true, false), TAG, "mirror");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(s_panel, true), TAG, "display on");

    ESP_RETURN_ON_ERROR(led_init(), TAG, "led");

    ESP_LOGI(TAG, "board up: %s %dx%d ST7789T (C6, BL@22%s)", BOARD_ID,
             BOARD_LCD_W, BOARD_LCD_H, s_led_absent ? ", no LED" : "");
    return ESP_OK;
}
