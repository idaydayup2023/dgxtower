/*
 * ST7789T panel driver for the Waveshare ESP32-S3-LCD-1.47 (non-B) port.
 *
 * The init table is transcribed register-for-register from the vendor's official
 * example panel driver:
 *   waveshareteam/ESP32-S3-LCD-1.47 @9e5be21,
 *   examples/esp-idf/01_lcd_demo/main/LCD_Driver/Vernon_ST7789T/Vernon_ST7789T.c
 *   (SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD,
 *    SPDX-License-Identifier: Apache-2.0 — see THIRD_PARTY_NOTICES.md).
 *
 * 16 bpp RGB565 only; color bytes are swapped by the LVGL flush (display.c),
 * which is what the vendor's example does too.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_lcd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int reset_gpio_num;           // panel RST (39 on this board), -1 for soft reset
    uint8_t bits_per_pixel;       // 16 only
    int x_gap, y_gap;             // window offset in the panel's 240x320 memory
} st7789_147_config_t;

// Install the panel on a SPI panel-io handle.
esp_err_t esp_lcd_new_panel_st7789_147(esp_lcd_panel_io_handle_t io,
                                       const st7789_147_config_t *config,
                                       esp_lcd_panel_handle_t *ret_panel);

#ifdef __cplusplus
}
#endif
