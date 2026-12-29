#!/usr/bin/env bash
# Flash XTEINK-Tag app partition ONLY (0x10000), keeping the stock bootloader.
# Usage: ./scripts/flash.sh <x3|x4> <serial-port>
# WARNING: some units (China-market / third-party channels) have USB flashing
# permanently locked via eFuse. If flashing fails to connect, do not force
# it — see README "鎖版警告". Flashing the wrong device's .bin (x3 vs x4)
# will not damage hardware but the panel will not work; reflash the right one.
set -euo pipefail
cd "$(dirname "$0")/.."
DEVICE="${1:-}"
PORT="${2:-}"
if [ "$DEVICE" != "x3" ] && [ "$DEVICE" != "x4" ]; then
  echo "Usage: ./scripts/flash.sh <x3|x4> <serial-port>" >&2
  ls /dev/ttyUSB* /dev/ttyACM* /dev/tty.usb* 2>/dev/null || true
  exit 1
fi
BIN=.pio/build/$DEVICE/firmware.bin
if [ ! -f "$BIN" ]; then
  echo "No firmware at $BIN — run ./scripts/build.sh $DEVICE first." >&2
  exit 1
fi
if [ -z "$PORT" ]; then
  echo "Serial ports:" >&2
  ls /dev/ttyUSB* /dev/ttyACM* /dev/tty.usb* 2>/dev/null || true
  echo "Re-run: ./scripts/flash.sh $DEVICE <port>" >&2
  exit 1
fi
if command -v esptool.py >/dev/null 2>&1; then ESPTOOL=esptool.py;
elif command -v esptool >/dev/null 2>&1; then ESPTOOL=esptool;
else ESPTOOL="python3 -m esptool"; fi
echo "Flashing $BIN -> $PORT @ 0x10000 (app only)"
$ESPTOOL --chip esp32c3 --port "$PORT" --baud 460800 write_flash 0x10000 "$BIN"
echo "Done. Watch boot log: pio device monitor -p $PORT -b 115200"
