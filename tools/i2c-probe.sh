#!/usr/bin/env bash
# I2C address probe via i2cdetect. Default is dry-run: prints the command.
# --probe actually probes the bus (read-only). Missing i2cdetect is a hard error.
set -euo pipefail

BUS=""
ADDRESS=""
PROBE=0

usage() {
  cat <<'EOF'
Usage: i2c-probe.sh --bus <n> [--address 0x68] [--probe]
  Default: dry-run — prints `i2cdetect -y <n>` and exits.
  --probe: run i2cdetect (read-only address scan; no writes).
  --address <hex>: also check the given 7-bit address in the probe output
  (e.g. 0x68 for DHT20). The check is textual: 'XX' = present.
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --bus) BUS="${2:-}"; shift 2 ;;
    --address) ADDRESS="${2:-}"; shift 2 ;;
    --probe) PROBE=1; shift ;;
    --dry-run) PROBE=0; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "i2c-probe.sh: unknown argument: $1" >&2; usage >&2; exit 2 ;;
  esac
done

if [[ -z "$BUS" ]]; then
  echo "i2c-probe.sh: --bus is required" >&2
  usage >&2
  exit 2
fi

if [[ "$PROBE" -eq 0 ]]; then
  echo "[dry-run] Would probe: i2cdetect -y $BUS${ADDRESS:+ --address $ADDRESS}"
  echo "[dry-run] No bus was probed."
  exit 0
fi

if ! command -v i2cdetect >/dev/null 2>&1; then
  echo "i2c-probe.sh: i2cdetect not found on PATH" >&2
  exit 1
fi

if [[ ! -e "/dev/i2c-$BUS" ]]; then
  echo "i2c-probe.sh: /dev/i2c-$BUS does not exist" >&2
  exit 1
fi

OUT="$(i2cdetect -y "$BUS")"
printf '%s\n' "$OUT"

if [[ -n "$ADDRESS" ]]; then
  HEX="$(printf '%s' "$ADDRESS" | sed 's/^0x//i')"
  if [[ ! "$HEX" =~ ^[0-9a-fA-F]{1,2}$ ]]; then
    echo "i2c-probe.sh: --address must be a 7-bit hex address (e.g. 0x68)" >&2
    exit 2
  fi
  HEX="$(printf '%02x' $((16#${HEX^^})))" 2>/dev/null || exit 2
  if grep -qiE "^${HEX:0:2}:.*\b${HEX}\b" <<<"$OUT"; then
    echo "Address 0x$HEX: present (XX in i2cdetect output)"
  else
    echo "Address 0x$HEX: NOT present in i2cdetect output"
    exit 1
  fi
fi

exit 0
