#!/usr/bin/env bash
# STM32F4 flash wrapper (OpenOCD or st-flash). Default is dry-run.
# --flash actually flashes; missing tools are a hard error there.
set -euo pipefail

ELF=""
BUILD_DIR="build"
TARGET="stm32f4x"
BACKEND="auto"
FLASH=0

usage() {
  cat <<'EOF'
Usage: stm32-flash.sh --elf <firmware.elf> [--build-dir <dir>] [--target <openocd-target>] [--backend openocd|st-flash|auto] [--flash]
  Default: dry-run — prints the flash command and exits without flashing.
  --flash: actually flash (operator only; requires the backend tool on PATH).
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --elf) ELF="${2:-}"; shift 2 ;;
    --build-dir) BUILD_DIR="${2:-}"; shift 2 ;;
    --target) TARGET="${2:-}"; shift 2 ;;
    --backend) BACKEND="${2:-}"; shift 2 ;;
    --flash) FLASH=1; shift ;;
    --dry-run) FLASH=0; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "stm32-flash.sh: unknown argument: $1" >&2; usage >&2; exit 2 ;;
  esac
done

if [[ -z "$ELF" ]]; then
  echo "stm32-flash.sh: --elf is required" >&2
  usage >&2
  exit 2
fi

case "$BACKEND" in
  auto) backend="auto" ;;
  openocd|st-flash) backend="$BACKEND" ;;
  *) echo "stm32-flash.sh: --backend must be openocd, st-flash, or auto" >&2; exit 2 ;;
esac

if [[ "$FLASH" -eq 0 ]]; then
  if command -v openocd >/dev/null 2>&1; then
    echo "[dry-run] Would flash (openocd): openocd -f interface/stlink.cfg -f target/$TARGET.cfg -c \"program $ELF verify reset exit\""
  elif command -v st-flash >/dev/null 2>&1; then
    echo "[dry-run] Would flash (st-flash): st-flash write $ELF"
  else
    echo "[dry-run] Would flash: openocd -f interface/stlink.cfg -f target/$TARGET.cfg -c \"program $ELF verify reset exit\"  OR  st-flash write $ELF"
    echo "[dry-run] WARNING: neither openocd nor st-flash is on PATH; --flash will fail until one is installed."
  fi
  echo "[dry-run] No board was touched. Re-run with --flash to flash."
  exit 0
fi

if [[ ! -f "$ELF" ]]; then
  echo "stm32-flash.sh: firmware file not found: $ELF" >&2
  exit 1
fi

if [[ "$backend" == "openocd" || "$backend" == "auto" ]] && command -v openocd >/dev/null 2>&1; then
  exec openocd -f interface/stlink.cfg -f "target/$TARGET.cfg" -c "program $ELF verify reset exit"
fi

if [[ "$backend" == "st-flash" || "$backend" == "auto" ]] && command -v st-flash >/dev/null 2>&1; then
  exec st-flash write "$ELF"
fi

echo "stm32-flash.sh: flashing tool not found (need openocd or st-flash on PATH)" >&2
exit 1
