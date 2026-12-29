#!/usr/bin/env python3
"""Check SDS011 PM2.5 / PM10 readings from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `SDS011` lines reporting PM2.5 and PM10 concentrations
in ug/m3 (0..1000); PASS when at least one reading with both
concentrations present and plausible is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_PM_RE = re.compile(
    r"(?i)\bSDS011\b[^\n]*?\bPM2\.5\s*[:=]?\s*(\d+(?:\.\d+)?)"
    r"[^\n]*?\bPM10\s*[:=]?\s*(\d+(?:\.\d+)?)")


def find_readings(text: str) -> list[tuple[float, float]]:
    return [(float(m.group(1)), float(m.group(2))) for m in _PM_RE.finditer(text)]


def report(readings: list[tuple[float, float]], source: str) -> int:
    plausible = [(a, b) for a, b in readings if 0 <= a <= 1000 and 0 <= b <= 1000]
    if not plausible:
        print(f"FAIL: no plausible SDS011 PM reading (0..1000 ug/m3) in {source}" +
              (f" (found {readings})" if readings else ""))
        return 1
    print(f"PASS: {len(plausible)} SDS011 reading(s) from {source} "
          f"(PM2.5 max={max(a for a, _ in plausible):.2f}, "
          f"PM10 max={max(b for _, b in plausible):.2f} ug/m3)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="SDS011 PM2.5/PM10 check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check SDS011 PM2.5/PM10 (0..1000 ug/m3) from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_readings(text), args.file)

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
        return report(find_readings("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
