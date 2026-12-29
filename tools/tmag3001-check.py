#!/usr/bin/env python3
"""Check TMAG3001 magnetic field reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `TMAG3001` lines reporting X, Y, Z magnetic field components
in gauss (-2..2); PASS when at least one plausible (x, y, z) triple
is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_X_RE = re.compile(
    r"(?i)\b(?:mag_)?(?:bx|x)(?:_gauss|_g)?\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_Y_RE = re.compile(
    r"(?i)\b(?:mag_)?(?:by|y)(?:_gauss|_g)?\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_Z_RE = re.compile(
    r"(?i)\b(?:mag_)?(?:bz|z)(?:_gauss|_g)?\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_NUM_RE = re.compile(r"-?\d+(?:\.\d+)?")
_DEV_RE = re.compile(r"(?i)\bTMAG3001\b")


def _plausible(x: float, y: float, z: float) -> bool:
    return all(-2 <= v <= 2 for v in (x, y, z))


def find_reports(text: str) -> list[tuple[float, float, float]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        x_m = _X_RE.search(line)
        y_m = _Y_RE.search(line)
        z_m = _Z_RE.search(line)
        if x_m and y_m and z_m:
            values = (float(x_m.group(1)), float(y_m.group(1)),
                      float(z_m.group(1)))
        else:
            # Scan after the device token so its digits are not read as a field.
            nums = _NUM_RE.findall(line[dev_m.end():])
            if len(nums) < 3:
                continue
            values = (float(nums[0]), float(nums[1]), float(nums[2]))
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[float, float, float]], source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible TMAG3001 X/Y/Z report (-2..2 gauss) in {source}")
        return 1
    xs = [r[0] for r in reports]
    ys = [r[1] for r in reports]
    zs = [r[2] for r in reports]
    print(f"PASS: {len(reports)} TMAG3001 report(s) from {source} "
          f"(X: {min(xs):.3f}..{max(xs):.3f}, "
          f"Y: {min(ys):.3f}..{max(ys):.3f}, "
          f"Z: {min(zs):.3f}..{max(zs):.3f} gauss)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="TMAG3001 magnetic field check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check TMAG3001 magnetic field components (X, Y, Z in gauss, -2..2) from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_reports(text), args.file)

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
        return report(find_reports("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
