#!/usr/bin/env bash
# Build XTEINK-Tag firmware with PlatformIO.
set -euo pipefail
cd "$(dirname "$0")/.."
if ! command -v pio >/dev/null 2>&1; then
  echo "PlatformIO not found. Install: pip install platformio  (or: brew install platformio)" >&2
  exit 1
fi
pio run -e "${1:-x3}"
BIN=.pio/build/${1:-x3}/firmware.bin
echo "Built: $BIN ($(stat -c%s "$BIN" 2>/dev/null || stat -f%z "$BIN") bytes)"
echo "Flash app-only (keeps stock bootloader): ./scripts/flash.sh <x3|x4> <port>"
