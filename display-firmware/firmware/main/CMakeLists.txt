idf_component_register(
    SRCS "main.c" "ui.c" "spark_data.c" "settings.c" "net.c" "console_cmds.c" "link.c" "status.c" "panel_alarm.c" "tower_fan.c" "tower_fan_policy.c" "thermal_ctrl.c" "tower_remote.c" "remote_protocol.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES
        board
        board_api
        console
        esp_driver_usb_serial_jtag
        esp_driver_uart
        esp_driver_gpio
        esp_driver_ledc
        mbedtls
        esp_wifi
        esp_netif
        esp_event
        nvs_flash
        esp_http_client
        esp_timer
        esp_app_format
        esp_https_server
        app_update
        json
    EMBED_TXTFILES "tower_remote.html")
