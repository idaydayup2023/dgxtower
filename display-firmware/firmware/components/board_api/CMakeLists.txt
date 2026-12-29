# The board contract (board.h, display.h): header-only. Each board component under
# firmware/boards/<id>/board implements it and provides include/board_config.h.
# (The power light is opt-in via BOARD_HAS_POWER_LIGHT so this stays compile-free:
# board.h includes board_config.h from the board component — a .c here would need
# the board in REQUIRES and the dependency would be circular.)
idf_component_register(INCLUDE_DIRS "include" REQUIRES esp_common)
