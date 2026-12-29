// LVGL on the ST7789T 172x320 strip. LVGL renders portrait in 40-row strips; the
// panel's RAMCTRL (0xB0 = 0x00, 0xE8) expects RGB565 low byte first, matching LVGL's
// in-memory order, so the strip is sent without a byte swap. A strip is
// 13.7 KB, about 9 ms on the vendor's 12 MHz bus.
// Rotation: the canvas stays portrait (172x320). `ccw` is the operator-confirmed
// portrait scan; `ccwr` keeps that scan and flips the rendered image 180 degrees.
// `cw` retains the panel's other native orientation; `rot none` is unsupported.

#include "board.h"
#include "display.h"
#include "board_lcd.h"

#include <stdbool.h>

#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"

#define STRIP_ROWS 40

static const char *TAG = "display";
static SemaphoreHandle_t s_lock;
static SemaphoreHandle_t s_sent;            // given when a strip's DMA has finished
static uint8_t *s_flip_buf;
static display_rot_t s_rot = BOARD_DEFAULT_ROTATION;
static bool s_lit;                          // backlight on yet

// the power light's blink self-tick (board.c); lives here so no task is added
void board_led_tick(uint32_t elapsed_ms);

static uint32_t tick_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

// The SPI ISR only signals: LVGL is not safe to call from here (an ISR that runs
// while flash is busy, saving settings, can't call code that lives in flash).
static bool IRAM_ATTR strip_sent(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *ctx)
{
    BaseType_t woke = pdFALSE;
    xSemaphoreGiveFromISR(s_sent, &woke);
    return woke == pdTRUE;
}

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px_map)
{
    int x1 = a->x1, y1 = a->y1, x2 = a->x2, y2 = a->y2;
    uint8_t *pixels = px_map;
    if (s_rot == DISPLAY_ROT_CCWR) {
        int w = lv_area_get_width(a), h = lv_area_get_height(a);
        lv_draw_buf_t *active = lv_display_get_buf_active(d);
        int stride = active ? (int)(active->header.stride / sizeof(uint16_t)) : w;
        const uint16_t *src = (const uint16_t *)px_map;
        uint16_t *dst = (uint16_t *)s_flip_buf;
        for (int y = 0; y < h; y++) {
            const uint16_t *src_row = src + y * stride;
            uint16_t *dst_row = dst + (h - 1 - y) * w;
            for (int x = 0; x < w; x++) dst_row[w - 1 - x] = src_row[x];
        }
        x1 = BOARD_UI_W - 1 - a->x2;
        x2 = BOARD_UI_W - 1 - a->x1;
        y1 = BOARD_UI_H - 1 - a->y2;
        y2 = BOARD_UI_H - 1 - a->y1;
        pixels = (uint8_t *)s_flip_buf;
    }
    esp_lcd_panel_draw_bitmap(board_lcd_panel(), x1, y1, x2 + 1, y2 + 1, pixels);
    xSemaphoreTake(s_sent, portMAX_DELAY);  // the DMA reads px_map until this
    // Light the backlight once a real screen (not LVGL's empty default) is on the glass.
    if (!s_lit && lv_display_flush_is_last(d) && lv_obj_get_child_count(lv_screen_active()) > 0) {
        board_backlight(true);
        s_lit = true;
    }
    lv_display_flush_ready(d);
}

static void lvgl_task(void *arg)
{
    uint32_t last = tick_ms();
    while (1) {
        uint32_t wait = 100;
        if (display_lock(-1) == ESP_OK) {
            wait = lv_timer_handler();
            display_unlock();
        }
        uint32_t now = tick_ms();
        board_led_tick(now - last);
        last = now;
        vTaskDelay(pdMS_TO_TICKS(wait < 5 ? 5 : wait > 100 ? 100 : wait));
    }
}

esp_err_t display_start(display_rot_t rot)
{
    s_lock = xSemaphoreCreateRecursiveMutex();
    s_sent = xSemaphoreCreateBinary();
    size_t buf_bytes = BOARD_UI_W * STRIP_ROWS * 2;
    void *buf = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_flip_buf = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!s_lock || !s_sent || !buf || !s_flip_buf) return ESP_ERR_NO_MEM;

    const esp_lcd_panel_io_callbacks_t cbs = {.on_color_trans_done = strip_sent};
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_register_event_callbacks(board_lcd_io(), &cbs, NULL), TAG, "callbacks");
    if (display_set_rotation(rot) != ESP_OK) display_set_rotation(BOARD_DEFAULT_ROTATION);

    lv_init();
    lv_tick_set_cb(tick_ms);
    lv_display_t *d = lv_display_create(BOARD_UI_W, BOARD_UI_H);
    if (!d) return ESP_FAIL;
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, buf, NULL, buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush_cb);
    // ESP32-C6 is single-core; core 1 is invalid and triggers an assert/reboot loop.
    return xTaskCreatePinnedToCore(lvgl_task, "lvgl", 8192, NULL, 5, NULL, 0) == pdPASS ? ESP_OK : ESP_FAIL;
}

esp_err_t display_lock(int timeout_ms)
{
    TickType_t t = timeout_ms < 0 ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_lock, t) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

void display_unlock(void) { xSemaphoreGiveRecursive(s_lock); }

esp_err_t display_set_rotation(display_rot_t rot)
{
    if (rot == DISPLAY_ROT_NONE) return ESP_ERR_NOT_SUPPORTED;   // the strip is portrait
    if (rot != DISPLAY_ROT_CCW && rot != DISPLAY_ROT_CW && rot != DISPLAY_ROT_CCWR)
        return ESP_ERR_NOT_SUPPORTED;
    esp_lcd_panel_handle_t p = board_lcd_panel();
    ESP_RETURN_ON_ERROR(esp_lcd_panel_swap_xy(p, false), TAG, "swap");
    bool mx = rot == DISPLAY_ROT_CW;
    bool my = rot == DISPLAY_ROT_CCW || rot == DISPLAY_ROT_CCWR;
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(p, mx, my), TAG, "mirror");
    s_rot = rot;                                                    // the caller redraws everything
    return ESP_OK;
}

display_rot_t display_get_rotation(void) { return s_rot; }
