#!/usr/bin/env bash
# Clean-slate flash for the 2WD1M car.
#
# Every flash ERASES NVS first (0x9000, 0x5000 on the huge_app layout), so the
# car always comes up at defaults: no saved routers, default mode, default
# speed, no remembered telemetry, no crash counters. The firmware's own
# defaults live in code, so a wiped car is a working car.
#
# Usage:  tools/flash-clean.sh [PORT]        (default COM3)
# Env:    ARDUINO_CLI, ESPTOOL, BUILD override the tool/build paths.
set -euo pipefail

PORT="${1:-COM3}"
SKETCH_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${BUILD:-/e/Project/Genum_BALANCE_BOT/build_out_fix}"
ARDUINO_CLI="${ARDUINO_CLI:-/d/ArduinoIDE/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe}"
ESPTOOL="${ESPTOOL:-/d/DevCache/Arduino15/packages/esp32/tools/esptool_py/5.3.1/esptool.exe}"
export ARDUINO_DATA_DIR="${ARDUINO_DATA_DIR:-/d/DevCache/Arduino15}"

echo "== compile =="
"$ARDUINO_CLI" compile \
  --fqbn esp32:esp32:esp32:PartitionScheme=huge_app \
  --libraries "$SKETCH_DIR/libraries" \
  --build-path "$BUILD" \
  "$SKETCH_DIR"

echo "== erase NVS (defaults: routers, mode, speed, telemetry, crash log) =="
# 921600 fails verify on this CH340 link, so stay at 115200.
"$ESPTOOL" --chip esp32 -p "$PORT" -b 115200 erase-region 0x9000 0x5000

echo "== write =="
"$ESPTOOL" --chip esp32 -p "$PORT" -b 115200 write-flash -z \
  --flash-mode dio --flash-freq 80m --flash-size 4MB \
  0x1000 "$BUILD/Genum_BALANCE_BOT.ino.bootloader.bin" \
  0x8000 "$BUILD/Genum_BALANCE_BOT.ino.partitions.bin" \
  0xe000 "$BUILD/boot_app0.bin" \
  0x10000 "$BUILD/Genum_BALANCE_BOT.ino.bin"

echo "== done: clean slate on $PORT =="
