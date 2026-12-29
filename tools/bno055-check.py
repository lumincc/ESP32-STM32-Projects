#!/usr/bin/env python3
"""Check BNO055 attitude reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `BNO055` lines reporting Euler angles (heading/pitch/roll);
PASS when at least one plausible set is seen (each angle -180..180).
Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time


def find_euler(text: str) -> list[tuple[float, float, float]]:
    return [(float(m.group(1)), float(m.group(2)), float(m.group(3)))
            for m in re.finditer(
                r"(?i)\bBNO055\b.*\bheading\s*(-?\d+(?:\.\d+)?).*"
                r"\bpitch\s*(-?\d+(?:\.\d+)?).*"
                r"\broll\s*(-?\d+(?:\.\d+)?)", text)]


def report(euler: list[tuple[float, float, float]], source: str) -> int:
    plausible = [e for e in euler if all(-180 <= v <= 180 for v in e)]
    if not plausible:
        print(f"FAIL: no plausible BNO055 Euler set (-180..180) in {source}" +
              (f" (found {euler})" if euler else ""))
        return 1
    print(f"PASS: {len(plausible)} BNO055 Euler set(s) from {source}")
    for h, p, r in plausible[:3]:
        print(f"  heading={h:.2f} pitch={p:.2f} roll={r:.2f}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="BNO055 attitude check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check BNO055 Euler angles (-180..180) from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_euler(text), args.file)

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
        return report(find_euler("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
