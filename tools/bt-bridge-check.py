#!/usr/bin/env python3
"""Check BLE -> USB HID bridge reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `BRIDGE` / `BT-BRIDGE` lines reporting a keyboard key
(0x00..0xFF) or mouse movement (dx/dy within -127..127) forwarded
from BLE input; PASS when at least one key report and at least one
mouse movement are seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_KEY_RE = re.compile(
    r"(?i)\b(?:BRIDGE|BT-BRIDGE)\b.*\bkey\s*[:=]?\s*(0x[0-9a-fA-F]{1,2}|\d{1,3})\b")
_MOUSE_RE = re.compile(
    r"(?i)\b(?:BRIDGE|BT-BRIDGE)\b.*\bmouse\b[^\n]*?\bdx\s*[:=]?\s*(-?\d+)"
    r"[^\n]*?\bdy\s*[:=]?\s*(-?\d+)")


def find_reports(text: str) -> tuple[list[int], list[tuple[int, int]]]:
    keys = []
    for m in _KEY_RE.finditer(text):
        token = m.group(1)
        keys.append(int(token, 16) if token.lower().startswith("0x") else int(token))
    mouse = [(int(m.group(1)), int(m.group(2))) for m in _MOUSE_RE.finditer(text)]
    return keys, mouse


def report(keys: list[int], mouse: list[tuple[int, int]], source: str) -> int:
    plausible_keys = [k for k in keys if 0 <= k <= 255]
    plausible_mouse = [(x, y) for x, y in mouse if -127 <= x <= 127 and -127 <= y <= 127]
    if not plausible_keys:
        print(f"FAIL: no plausible BRIDGE key report (0..255) in {source}" +
              (f" (found {keys})" if keys else ""))
        return 1
    if not plausible_mouse:
        print(f"FAIL: no plausible BRIDGE mouse movement (-127..127) in {source}" +
              (f" (found {mouse})" if mouse else ""))
        return 1
    print(f"PASS: {len(plausible_keys)} key report(s), "
          f"{len(plausible_mouse)} mouse movement(s) from {source}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="BLE -> USB HID bridge check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check BT-BRIDGE key/mouse reports from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(*find_reports(text), args.file)

    if not args.port:
        print("ERROR: --port or --file is required (or use --dry-run)", file=sys.stderr)
        return 2

    try:
        import serial
    except ModuleNotFoundError:
        print("ERROR: pyserial is not installed", file=sys.stderr)
        return 2

    try:
        deadline = time.time() + args.duration
        with serial.Serial(args.port, args.baud, timeout=1) as ser:
            chunks = []
            while time.time() < deadline:
                chunk = ser.read(256)
                if chunk:
                    chunks.append(chunk.decode(errors="replace"))
        return report(*find_reports("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
