#!/usr/bin/env python3
"""Check BMS CSV rows and CAN 0x300 pack frames from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `BMS` CSV rows (pack voltage V, current A, cell delta mV)
and `CAN` frames with ID 0x300 carrying pack telemetry; PASS when
at least one plausible BMS row (voltage 0..100 V, current -500..500 A,
delta 0..1000 mV) and at least one 0x300 frame are seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_BMS_RE = re.compile(
    r"(?i)\bBMS\b[^\n]*?\bvoltage\s*[:=]?\s*(-?\d+(?:\.\d+)?)"
    r"[^\n]*?\bcurrent\s*[:=]?\s*(-?\d+(?:\.\d+)?)"
    r"[^\n]*?\bdelta\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_CAN_RE = re.compile(
    r"(?i)\bCAN\b[^\n]*?\bid\s*[:=]?\s*(0x[0-9a-fA-F]+|\d+)")


def find_reports(text: str) -> tuple[list[tuple[float, float, float]], list[int]]:
    rows = [(float(m.group(1)), float(m.group(2)), float(m.group(3)))
            for m in _BMS_RE.finditer(text)]
    ids = []
    for m in _CAN_RE.finditer(text):
        token = m.group(1)
        ids.append(int(token, 16) if token.lower().startswith("0x") else int(token))
    return rows, ids


def report(rows: list[tuple[float, float, float]], ids: list[int], source: str) -> int:
    plausible = [(v, c, d) for v, c, d in rows
                 if 0 <= v <= 100 and -500 <= c <= 500 and 0 <= d <= 1000]
    if not plausible:
        print(f"FAIL: no plausible BMS row (V 0..100, A -500..500, delta 0..1000 mV) in {source}" +
              (f" (found {rows})" if rows else ""))
        return 1
    if 0x300 not in ids:
        print(f"FAIL: no CAN frame with ID 0x300 in {source}" +
              (f" (found ids {[hex(i) for i in ids]})" if ids else ""))
        return 1
    print(f"PASS: {len(plausible)} BMS row(s), {ids.count(0x300)} CAN 0x300 frame(s) from {source} "
          f"(pack max={max(v for v, _, _ in plausible):.2f} V)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="BMS CSV / CAN 0x300 check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check BMS CSV rows and CAN 0x300 frames from {target}. No port was opened.")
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
