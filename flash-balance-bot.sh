#!/usr/bin/env bash
# Flash the Balance Bot safely. App-only image at 0x10000. Never flash merged bin.
set -e
cd "$(dirname "$0")"
PORT="${1:-COM4}"
BAUD=115200
BIN="build_out_2000/Genum_BALANCE_BOT.ino.bin"
ESPTOOL="D:/DevCache/Arduino15/packages/esp32/tools/esptool_py/5.3.1/esptool.exe"
# Balance Bot hardware = old self-balance car. Confirm the real MAC once and put
# it here, so a wrong-port flash cannot hit another fleet car.
EXPECTED_MAC="${EXPECTED_MAC:-3c:e9:0e:41:d8:fc}"

echo "=== 1. Confirm the board on $PORT ==="
"$ESPTOOL" --port "$PORT" --baud "$BAUD" flash-id | grep -E "MAC|Chip type"
if [ -n "$EXPECTED_MAC" ]; then
  read -p "Is the MAC above $EXPECTED_MAC ? (y/n) " ok
  [ "$ok" = "y" ] || { echo "Aborted: wrong car."; exit 1; }
else
  read -p "Is this the Balance Bot board? (y/n) " ok
  [ "$ok" = "y" ] || { echo "Aborted: wrong car."; exit 1; }
fi

echo "=== 2. Flash app-only at 0x10000 ==="
"$ESPTOOL" --port "$PORT" --baud "$BAUD" write_flash 0x10000 "$BIN"
echo "Done. Hash verified by esptool."
