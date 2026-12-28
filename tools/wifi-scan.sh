#!/usr/bin/env bash
# Wi-Fi AP scan via iw / nmcli. Default is dry-run: prints the command.
# --scan actually scans (read-only; no association, no password changes).
set -euo pipefail

IFACE=""
SCAN=0

usage() {
  cat <<'EOF'
Usage: wifi-scan.sh --iface <interface> [--scan]
  Default: dry-run — prints the scan command and exits.
  --scan: run `iw dev <iface> scan` (read-only AP scan; no association).
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --iface) IFACE="${2:-}"; shift 2 ;;
    --scan) SCAN=1; shift ;;
    --dry-run) SCAN=0; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "wifi-scan.sh: unknown argument: $1" >&2; usage >&2; exit 2 ;;
  esac
done

if [[ -z "$IFACE" ]]; then
  echo "wifi-scan.sh: --iface is required" >&2
  usage >&2
  exit 2
fi

if [[ "$SCAN" -eq 0 ]]; then
  echo "[dry-run] Would scan: iw dev $IFACE scan"
  echo "[dry-run] No scan was started."
  exit 0
fi

if ! command -v iw >/dev/null 2>&1; then
  echo "wifi-scan.sh: iw not found on PATH" >&2
  exit 1
fi

if [[ ! -e "/sys/class/net/$IFACE" ]]; then
  echo "wifi-scan.sh: interface $IFACE not found" >&2
  exit 1
fi

exec iw dev "$IFACE" scan
