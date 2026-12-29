#pragma once
// Private to this board: the panel board.c brings up, for display.c.

#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"

// The ST7789 is 240x320 in its own terms; the UI is the 172x320 window the glass
// routes, offset by BOARD_LCD_X_GAP columns.
#define BOARD_LCD_W  172
#define BOARD_LCD_H  320

esp_lcd_panel_handle_t    board_lcd_panel(void);
esp_lcd_panel_io_handle_t board_lcd_io(void);
void                      board_backlight(bool on);
