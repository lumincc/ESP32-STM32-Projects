#!/usr/bin/env python3
"""BLE scan via bluetoothctl. Default is dry-run; --scan actually scans.

Dry-run prints the scan command and exits. --scan runs a timed bluetoothctl
scan and prints discovered devices. No pairing or connection is performed.
"""

import argparse
import shutil
import subprocess
import sys
import time


def main() -> int:
    parser = argparse.ArgumentParser(description="BLE scan via bluetoothctl.")
    parser.add_argument("--duration", type=int, default=10, help="Scan seconds (default 10)")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not scan")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would run: bluetoothctl scan on for {args.duration}s, then print discovered devices.")
        print("[dry-run] No scan was started.")
        return 0

    if shutil.which("bluetoothctl") is None:
        print("ERROR: bluetoothctl not found on PATH", file=sys.stderr)
        return 2

    try:
        proc = subprocess.Popen(
            ["bluetoothctl", "scan", "on"],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        time.sleep(args.duration)
        proc.terminate()
        try:
            out, _ = proc.communicate(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            out, _ = proc.communicate(timeout=5)
    except OSError as exc:
        print(f"ERROR: cannot run bluetoothctl: {exc}", file=sys.stderr)
        return 2

    devices = [line for line in out.splitlines() if line.strip().startswith("Device")]
    print(f"Scanned for {args.duration}s. Devices found: {len(devices)}")
    for line in devices:
        print(line)
    if not devices:
        print("(no devices discovered)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
