#!/usr/bin/env bash
# ESP32-S3 flash wrapper. Default is dry-run: prints the command, flashes nothing.
# Use --flash only when an operator has attached a board.
set -euo pipefail

PORT=""
BUILD_DIR="build"
CHIP="esp32s3"
BAUD="460800"
FLASH=0
IDF_PATH="${ESP_IDF_PATH:-$HOME/esp/esp-idf}"

usage() {
  cat <<'EOF'
Usage: esp32-flash.sh --port <serial-port> [--build-dir <dir>] [--chip esp32s3] [--baud <rate>] [--flash]
  Default: dry-run — prints the flash command and exits without flashing.
  --flash: actually flash (operator only; requires a connected board).
  --dry-run: same as default (explicit).
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --port) PORT="${2:-}"; shift 2 ;;
    --build-dir) BUILD_DIR="${2:-}"; shift 2 ;;
    --chip) CHIP="${2:-}"; shift 2 ;;
    --baud) BAUD="${2:-}"; shift 2 ;;
    --flash) FLASH=1; shift ;;
    --dry-run) FLASH=0; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "esp32-flash.sh: unknown argument: $1" >&2; usage >&2; exit 2 ;;
  esac
done

if [[ -z "$PORT" ]]; then
  echo "esp32-flash.sh: --port is required" >&2
  usage >&2
  exit 2
fi

if [[ "$FLASH" -eq 0 ]]; then
  echo "[dry-run] Would flash: idf.py -p $PORT -b $BAUD --build-dir $BUILD_DIR flash"
  echo "[dry-run] Fallback if idf.py is unavailable: esptool.py --chip $CHIP --port $PORT --baud $BAUD write-flash (addresses/files from $BUILD_DIR/flasher_args.json)"
  echo "[dry-run] No board was touched. Re-run with --flash to flash."
  exit 0
fi

if [[ -f "$IDF_PATH/export.sh" ]]; then
  # shellcheck disable=SC1091
  source "$IDF_PATH/export.sh" >/dev/null
else
  echo "esp32-flash.sh: ESP-IDF export.sh not found at $IDF_PATH/export.sh" >&2
  exit 1
fi

if [[ ! -d "$BUILD_DIR" ]]; then
  echo "esp32-flash.sh: build directory not found: $BUILD_DIR" >&2
  exit 1
fi

if command -v idf.py >/dev/null 2>&1; then
  exec idf.py -p "$PORT" -b "$BAUD" --build-dir "$BUILD_DIR" flash
fi

if command -v esptool.py >/dev/null 2>&1 || command -v esptool >/dev/null 2>&1; then
  ESPTOOL="$(command -v esptool.py || command -v esptool)"
  if [[ -f "$BUILD_DIR/flasher_args.json" ]]; then
    mapfile -t pairs < <(python3 - "$BUILD_DIR/flasher_args.json" <<'PY'
import json, sys
with open(sys.argv[1]) as fh:
    data = json.load(fh)
for key in data.get("flash_files", []):
    print(key["address"], key["file"])
PY
)
    if [[ ${#pairs[@]} -eq 0 ]]; then
      echo "esp32-flash.sh: no flash_files in $BUILD_DIR/flasher_args.json" >&2
      exit 1
    fi
    exec "$ESPTOOL" --chip "$CHIP" --port "$PORT" --baud "$BAUD" write-flash "${pairs[@]}"
  fi
  echo "esp32-flash.sh: idf.py unavailable and $BUILD_DIR/flasher_args.json missing" >&2
  exit 1
fi

echo "esp32-flash.sh: neither idf.py nor esptool.py/esptool is available" >&2
exit 1
