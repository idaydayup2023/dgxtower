#!/bin/bash
# Run on development Mac or Linux with ESP-IDF v5.5.x already exported. No device/network writes.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${IDF_PATH:?Export official ESP-IDF v5.5.6 before running}"
make build BOARD=waveshare-esp32c6-lcd-1.47 VARIANT=nativeusb
make build BOARD=waveshare-esp32c6-lcd-1.47 VARIANT=default
python tools/package_tower.py
