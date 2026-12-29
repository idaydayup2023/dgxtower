idf_component_register(
    SRCS "board.c" "display.c" "st7789_147.c"
    INCLUDE_DIRS "include" "."
    REQUIRES board_api
    PRIV_REQUIRES
        esp_driver_gpio
        esp_driver_spi
        esp_driver_rmt
        esp_driver_ledc
        esp_lcd
        esp_timer
        lvgl__lvgl
        espressif__led_strip)
