// ST7789T panel for the 1.47" strip. Init table transcribed from Waveshare's
// official example Vernon_ST7789T.c (Apache-2.0, (c) Waveshare) - see the header
// for the exact source, and THIRD_PARTY_NOTICES.md for the notice.
//
// 11-26 C6 route: re-verified register-by-register against the C6 board's own vendor
// init (Demo package ESP-IDF/ESP32-C6-LCD-1.47-Test/main/LCD_Driver/
// Vernon_ST7789T/Vernon_ST7789T.c:159-207) — 0x3A/0xB0/0xB2/0xB7/0xBB/0xC0/0xC2/
// 0xC3/0xC4/0xC6/0xD0/0xE0/0xE1/0x21/SLPOUT/DISPON match verbatim; table reused per
// the supervisor's ruling. Two known deltas, both deliberate: 0x36 is sent fixed
// 0x00 there (we own MADCTL via display.c rotation), and 0xD0 uses len 1 there
// (vendor slip — ST7789 PWCTRL1 takes two params; we keep len 2 per the datasheet).

#include "st7789_147.h"

#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_lcd_panel_interface.h"   // the complete esp_lcd_panel_t for custom panels
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "st7789_147";

// ST7789 commands (the subset this panel uses)
#define CMD_SLPOUT   0x11
#define CMD_DISPON   0x29
#define CMD_DISPOFF  0x28
#define CMD_CASET    0x2A
#define CMD_RASET    0x2B
#define CMD_RAMWR    0x2C
#define CMD_MADCTL   0x36
#define CMD_COLMOD   0x3A
#define CMD_SWRESET  0x01

// MADCTL bits, ST7789 datasheet
#define MADCTL_MY    0x80
#define MADCTL_MV    0x40
#define MADCTL_MX    0x20
#define MADCTL_BGR   0x08

typedef struct {
    esp_lcd_panel_t base;
    esp_lcd_panel_io_handle_t io;
    int reset_gpio_num;
    uint8_t madctl;
    int x_gap, y_gap;
    uint8_t bpp;
} panel_t;

static esp_err_t panel_del(esp_lcd_panel_t *p)
{
    panel_t *st = __containerof(p, panel_t, base);
    if (st->reset_gpio_num >= 0) gpio_reset_pin(st->reset_gpio_num);
    free(st);
    return ESP_OK;
}

static esp_err_t panel_reset(esp_lcd_panel_t *p)
{
    panel_t *st = __containerof(p, panel_t, base);
    if (st->reset_gpio_num >= 0) {
        gpio_set_level(st->reset_gpio_num, 0);
        vTaskDelay(pdMS_TO_TICKS(10));
        gpio_set_level(st->reset_gpio_num, 1);
        vTaskDelay(pdMS_TO_TICKS(10));
    } else {
        esp_lcd_panel_io_tx_param(st->io, CMD_SWRESET, NULL, 0);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return ESP_OK;
}

// Every register below is transcribed from the vendor example's panel_st7789t_init
// (Vernon_ST7789T.c:158-205); comments are the vendor's, kept for auditability.
static esp_err_t panel_init(esp_lcd_panel_t *p)
{
    panel_t *st = __containerof(p, panel_t, base);
    esp_lcd_panel_io_handle_t io = st->io;

    esp_lcd_panel_io_tx_param(io, CMD_SLPOUT, NULL, 0);          // exit sleep after POR
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_lcd_panel_io_tx_param(io, CMD_MADCTL, (uint8_t[]){ st->madctl }, 1);
    esp_lcd_panel_io_tx_param(io, CMD_COLMOD, (uint8_t[]){ 0x55 }, 1);   // 16 bits/pixel
    esp_lcd_panel_io_tx_param(io, 0xB0, (uint8_t[]){ 0x00, 0xE8 }, 2);   // RAMCTRL: RGB565 low byte first
    esp_lcd_panel_io_tx_param(io, 0xB2, (uint8_t[]){ 0x0c, 0x0c, 0x00, 0x33, 0x33 }, 5); // porch
    esp_lcd_panel_io_tx_param(io, 0xB7, (uint8_t[]){ 0x75 }, 1);         // gate control
    esp_lcd_panel_io_tx_param(io, 0xBB, (uint8_t[]){ 0x1A }, 1);         // VCOM
    esp_lcd_panel_io_tx_param(io, 0xC0, (uint8_t[]){ 0x80 }, 1);         // LCM control
    esp_lcd_panel_io_tx_param(io, 0xC2, (uint8_t[]){ 0x01, 0xff }, 2);   // VDV/VRH enable
    esp_lcd_panel_io_tx_param(io, 0xC3, (uint8_t[]){ 0x13 }, 1);         // VRH set
    esp_lcd_panel_io_tx_param(io, 0xC4, (uint8_t[]){ 0x20 }, 1);         // VDV set
    esp_lcd_panel_io_tx_param(io, 0xC6, (uint8_t[]){ 0x0F }, 1);         // frame rate 60 Hz
    esp_lcd_panel_io_tx_param(io, 0xD0, (uint8_t[]){ 0xA4, 0xA1 }, 2);   // power control 1
    esp_lcd_panel_io_tx_param(io, 0xE0, (uint8_t[]){ 0xD0, 0x0D, 0x14, 0x0D, 0x0D, 0x09,
                                                     0x38, 0x44, 0x4E, 0x3A, 0x17, 0x18,
                                                     0x2F, 0x30 }, 14);  // positive gamma
    esp_lcd_panel_io_tx_param(io, 0xE1, (uint8_t[]){ 0xD0, 0x09, 0x0F, 0x08, 0x07, 0x14,
                                                     0x37, 0x44, 0x4D, 0x38, 0x15, 0x16,
                                                     0x2C, 0x2E }, 14);  // negative gamma
    esp_lcd_panel_io_tx_param(io, 0x21, NULL, 0);                         // inversion on
    esp_lcd_panel_io_tx_param(io, CMD_DISPON, NULL, 0);
    return ESP_OK;
}

static esp_err_t panel_draw_bitmap(esp_lcd_panel_t *p, int x1, int y1, int x2, int y2,
                                   const void *data)
{
    panel_t *st = __containerof(p, panel_t, base);
    assert(x1 < x2 && y1 < y2 && "start must be below end");
    x1 += st->x_gap; x2 += st->x_gap;
    y1 += st->y_gap; y2 += st->y_gap;
    esp_lcd_panel_io_tx_param(st->io, CMD_CASET, (uint8_t[]){
        (x1 >> 8) & 0xFF, x1 & 0xFF, ((x2 - 1) >> 8) & 0xFF, (x2 - 1) & 0xFF }, 4);
    esp_lcd_panel_io_tx_param(st->io, CMD_RASET, (uint8_t[]){
        (y1 >> 8) & 0xFF, y1 & 0xFF, ((y2 - 1) >> 8) & 0xFF, (y2 - 1) & 0xFF }, 4);
    size_t len = (size_t)(x2 - x1) * (y2 - y1) * st->bpp / 8;
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_color(st->io, CMD_RAMWR, data, len), TAG, "tx_color");
    return ESP_OK;
}

static esp_err_t panel_invert(esp_lcd_panel_t *p, bool invert)
{
    // The init table already runs inversion on (0x21) for this IPS strip; nothing
    // switches it back - the UI never calls this. Keep the entry honest as a no-op.
    (void)p; (void)invert;
    return ESP_OK;
}

static esp_err_t panel_mirror(esp_lcd_panel_t *p, bool mx, bool my)
{
    panel_t *st = __containerof(p, panel_t, base);
    st->madctl = (st->madctl & ~(MADCTL_MX | MADCTL_MY)) | (mx ? MADCTL_MX : 0) | (my ? MADCTL_MY : 0);
    esp_lcd_panel_io_tx_param(st->io, CMD_MADCTL, (uint8_t[]){ st->madctl }, 1);
    return ESP_OK;
}

static esp_err_t panel_swap_xy(esp_lcd_panel_t *p, bool swap)
{
    panel_t *st = __containerof(p, panel_t, base);
    st->madctl = swap ? st->madctl | MADCTL_MV : st->madctl & ~MADCTL_MV;
    esp_lcd_panel_io_tx_param(st->io, CMD_MADCTL, (uint8_t[]){ st->madctl }, 1);
    return ESP_OK;
}

static esp_err_t panel_set_gap(esp_lcd_panel_t *p, int x_gap, int y_gap)
{
    panel_t *st = __containerof(p, panel_t, base);
    st->x_gap = x_gap;
    st->y_gap = y_gap;
    return ESP_OK;
}

static esp_err_t panel_disp_on_off(esp_lcd_panel_t *p, bool on)
{
    panel_t *st = __containerof(p, panel_t, base);
    esp_lcd_panel_io_tx_param(st->io, on ? CMD_DISPON : CMD_DISPOFF, NULL, 0);
    return ESP_OK;
}

esp_err_t esp_lcd_new_panel_st7789_147(esp_lcd_panel_io_handle_t io,
                                       const st7789_147_config_t *config,
                                       esp_lcd_panel_handle_t *ret_panel)
{
    ESP_RETURN_ON_FALSE(io && config && ret_panel, ESP_ERR_INVALID_ARG, TAG, "arg");
    ESP_RETURN_ON_FALSE(config->bits_per_pixel == 16, ESP_ERR_NOT_SUPPORTED, TAG, "16bpp only");
    panel_t *st = calloc(1, sizeof(panel_t));
    if (!st) return ESP_ERR_NO_MEM;
    st->io = io;
    st->reset_gpio_num = config->reset_gpio_num;
    st->x_gap = config->x_gap;
    st->y_gap = config->y_gap;
    st->bpp = config->bits_per_pixel;
    st->madctl = MADCTL_BGR;                     // the vendor wires this strip BGR
    if (st->reset_gpio_num >= 0) {
        gpio_config_t rst = { .pin_bit_mask = 1ULL << st->reset_gpio_num,
                              .mode = GPIO_MODE_OUTPUT };
        esp_err_t e = gpio_config(&rst);
        if (e != ESP_OK) {
            free(st);
            return e;
        }
    }
    st->base.del = panel_del;
    st->base.reset = panel_reset;
    st->base.init = panel_init;
    st->base.draw_bitmap = panel_draw_bitmap;
    st->base.invert_color = panel_invert;
    st->base.mirror = panel_mirror;
    st->base.swap_xy = panel_swap_xy;
    st->base.set_gap = panel_set_gap;
    st->base.disp_on_off = panel_disp_on_off;
    *ret_panel = &st->base;
    return ESP_OK;
}
