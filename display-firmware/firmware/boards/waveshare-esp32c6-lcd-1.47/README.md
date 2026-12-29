# waveshare-esp32c6-lcd-1.47

The user's board, confirmed by the D-1 silk photo 11-26 ("**ESP32-C6-LCD-1.47-1**").
Vendor page: [Spotpear ESP32-C6-LCD-1.47 wiki](https://spotpear.cn/wiki/ESP32-C6-1.47-inch-LCD-Display-Screen-LVGL-SD-WIFI6-ST7789.html)
(S3 "1.47 non-B / SKU 28317" plan of 11-25 is **void** — see spark-status LEDGER;
do not port pins between the two boards.)

| | |
|---|---|
| Chip | unit01 serial `flash_id`: ESP32-C6FH8, 8 MB embedded flash; 512 KB SRAM, **no PSRAM**, WiFi6+BLE5. Read each other unit separately. |
| Display | 1.47", 172x320, color IPS, **ST7789T** over SPI (custom panel driver, `board/st7789_147.c`) |
| USB | USB-C socket; on-board bridge — **D-4 decides** (`1a86:7523` primary → default build, console on UART0; `303a:1001` fallback → `sdkconfig.nativeusb`) |
| Buttons | BOOT **and** RESET both exist (download mode: BOOT held → tap RESET → release RESET → release BOOT, vendor FAQ) |
| Unused in v0 | SD slot (1-bit SPI on 4/5/6/7 — shares MOSI/SCLK with the LCD), buttons beyond BOOT/RESET, WiFi as a data path is secondary (USB feed is primary) |

## Pins

| Signal | GPIO |
|---|---|
| LCD MOSI | 6 |
| LCD SCLK | 7 |
| LCD CS | 14 (C6 strapping pad VDD_SPI — vendor ships it this way) |
| LCD DC | 15 (C6 strapping pad JTAG-source — same standing) |
| LCD RST | 21 |
| LCD BL | 22 (LEDC PWM, high = on; vendor demo runs 75%) |
| Power light | 8 (one WS2812-format LED, RMT `led_strip`) |
| SD (unused) | CS 4, MISO 5, MOSI 6, SCLK 7, D1/D2 = NC |

## LCD pixel format

The panel init sets ST7789 RAMCTRL (`0xB0`) to `0x00, 0xE8`, which makes this
panel consume RGB565 pixels low byte first. LVGL's RGB565 buffer already uses that
byte order on the C6, so the flush callback sends the buffer as-is. Keep MADCTL BGR
enabled for this panel's red/blue subpixel order. A prior flush byte-swap caused the
purple/blue color cast reported on unit01; the corrected build still needs a physical
screen check.

Pin/init source of truth: the vendor **Demo package** (LEDGER-hashed
`4b960e8c…`), `ESP-IDF/ESP32-C6-LCD-1.47-Test/main/` — see THIRD_PARTY_NOTICES.md.

## How the display works here

Custom ST7789T panel driver (`st7789_147.c`) with the init table verified
register-by-register against the vendor's own C6 init (11-26, route B ruling);
x-offset 34 vendor-confirmed (`Offset_X 34`) but kept a compile-time knob
(`BOARD_LCD_X_GAP`) for demoshot calibration. LVGL renders portrait in 40-row
strips out of **internal DMA RAM** (no PSRAM exists; vendor demo runs 20 rows —
`STRIP_ROWS` is the budget knob).

The factory orientation is `rot ccwr`: it keeps the operator-confirmed `ccw` portrait
panel mode, then flips the rendered frame 180 degrees so the screen bottom is at the USB
end. `rot ccw` is the same portrait mode without the frame flip; `rot cw` is a different
panel mode and can render sideways on this unit. A saved rotation in NVS still takes
precedence; use `rot ccwr` once to update an existing unit.
The compact 172×320 UI hides GPU clock frequency and memory used/total to prevent overlap
with the GPU and MEM labels.

## Verified

The unit01 `flash_id` output was returned on 2026-11-29 and reports ESP32-C6FH8,
8 MB embedded flash, and 8 MB detected flash. The chip package has no FH8 marking
(per user inspection), so a package-marking photo/hash is not applicable; the serial
record is the evidence source for chip and flash capacity. On 2026-11-29, the operator
reported that `rot ccw` gave the correct portrait mode, with the USB end at the screen
top. `cw` was then observed sideways. v1.4.8 adds `ccwr` to preserve the `ccw` panel mode
and flip the frame 180 degrees; the live `ccwr` check and screenshot are pending, as are
the remaining D-phase checks.
