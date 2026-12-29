#pragma once
// Waveshare/Spotpear ESP32-C6-LCD-1.47 (the user's board, D-1 silk photo 11-26:
// "ESP32-C6-LCD-1.47-1"). unit01 D-3 serial flash_id reports ESP32-C6FH8,
// embedded Flash 8 MB; 512 KB SRAM, NO
// PSRAM, WiFi6+BLE5. A 1.47" 172x320 color IPS strip (ST7789 over SPI), portrait —
// the tall strip case, same glass geometry as the old S3 plan (x-offset 34 vendor-
// confirmed). One WS2812-format LED on GPIO8 (RMT led_strip, per the vendor IDF
// demo's RGB.c). USB-C with an on-board bridge — D-4 decides (1a86:7523 primary,
// 303a:1001 fallback). Pin source of truth (11-26): vendor Demo package,
// ESP-IDF/ESP32-C6-LCD-1.47-Test/main/{LCD_Driver/ST7789.h,RGB/RGB.h} — Apache-2.0
// (c) Waveshare, see THIRD_PARTY_NOTICES.md. The old S3 (28317 non-B) plan is void.

#define BOARD_ID            "waveshare-esp32c6-lcd-1.47"
#define BOARD_UI_W          172
#define BOARD_UI_H          320
#define BOARD_DISPLAY_MONO  0
#define BOARD_TOWER_PANEL_ALARM 1
#define BOARD_TOWER_FAN 1 // GPIO18, external open-drain sink; LED intentionally dark
#define BOARD_DEFAULT_ROTATION DISPLAY_ROT_CCWR // CCW portrait with a 180-degree flip; USB end at bottom
#define BOARD_UI_RING_DETAILS 0               // hide GPU MHz and memory used/total on the compact screen

// ST7789 is 240x320 in glass terms; a 172-wide window sits centred -> column offset
// (34) in portrait. Vendor Arduino demo says Offset_X 34; still a compile-time knob
// for demoshot calibration (0/20/34) on the real bench, no guess-welding.
#ifndef BOARD_LCD_X_GAP
#define BOARD_LCD_X_GAP     34
#endif
#ifndef BOARD_LCD_Y_GAP
#define BOARD_LCD_Y_GAP     0
#endif
