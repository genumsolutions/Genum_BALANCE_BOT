#!/usr/bin/env bash
# Flash the 2WD car safely. App-only image at 0x10000. Never flash merged bin.
set -e
PORT="${1:-COM4}"
BAUD=115200
BIN="Genum_2WD1M_CAR.ino.bin"
ESPTOOL="C:/Users/caspe/AppData/Local/Arduino15/packages/esp32/tools/esptool_py/5.3.1/esptool.exe"

echo "=== 1. Confirm car by MAC (must be 08:f9:e0:e3:75:58) ==="
"$ESPTOOL" --port "$PORT" --baud "$BAUD" flash-id | grep -E "MAC|Chip type"
echo
read -p "Is the MAC above 08:f9:e0:e3:75:58 ? (y/n) " ok
[ "$ok" = "y" ] || { echo "Aborted: wrong car."; exit 1; }

echo "=== 2. Flash app-only at 0x10000 ==="
"$ESPTOOL" --port "$PORT" --baud "$BAUD" write_flash 0x10000 "$BIN"
echo "Done. Hash verified by esptool."