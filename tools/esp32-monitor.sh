#!/usr/bin/env bash
# ESP32-S3 serial monitor wrapper. Default is dry-run: prints the command.
# --monitor actually opens the serial port (operator only).
set -euo pipefail

PORT=""
BAUD="115200"
MONITOR=0
IDF_PATH="${ESP_IDF_PATH:-$HOME/esp/esp-idf}"

usage() {
  cat <<'EOF'
Usage: esp32-monitor.sh --port <serial-port> [--baud <rate>] [--monitor]
  Default: dry-run — prints the monitor command and exits.
  --monitor: open the port via idf.py monitor, or a plain pyserial reader if idf.py is unavailable.
  --dry-run: same as default (explicit).
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --port) PORT="${2:-}"; shift 2 ;;
    --baud) BAUD="${2:-}"; shift 2 ;;
    --monitor) MONITOR=1; shift ;;
    --dry-run) MONITOR=0; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "esp32-monitor.sh: unknown argument: $1" >&2; usage >&2; exit 2 ;;
  esac
done

if [[ -z "$PORT" ]]; then
  echo "esp32-monitor.sh: --port is required" >&2
  usage >&2
  exit 2
fi

if [[ "$MONITOR" -eq 0 ]]; then
  echo "[dry-run] Would monitor: idf.py -p $PORT -b $BAUD monitor"
  echo "[dry-run] Fallback if idf.py is unavailable: python3 serial read loop on $PORT at $BAUD baud"
  echo "[dry-run] No serial port was opened."
  exit 0
fi

if [[ -f "$IDF_PATH/export.sh" ]]; then
  # shellcheck disable=SC1091
  source "$IDF_PATH/export.sh" >/dev/null
fi

if command -v idf.py >/dev/null 2>&1; then
  exec idf.py -p "$PORT" -b "$BAUD" monitor
fi

python3 - "$PORT" "$BAUD" <<'PY'
import sys
try:
    import serial
except ModuleNotFoundError:
    sys.exit("esp32-monitor.sh: pyserial not installed")
try:
    with serial.Serial(sys.argv[1], int(sys.argv[2]), timeout=1) as s:
        while True:
            data = s.readline()
            if data:
                sys.stdout.write(data.decode(errors="replace"))
                sys.stdout.flush()
except KeyboardInterrupt:
    pass
PY
