#!/usr/bin/env python3
"""Check LD2410C mmWave presence reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `LD2410C` lines reporting moving/still target state with
distance and energy; PASS when at least one plausible report
(distance 0..500 cm) is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time


def find_reports(text: str) -> list[float]:
    return [float(m.group(1)) for m in re.finditer(
        r"(?i)\bLD2410C\b.*\b(?:moving|still)\b.*\bdist(?:ance)?\s*(\d+(?:\.\d+)?)",
        text)]


def report(distances: list[float], source: str) -> int:
    plausible = [d for d in distances if 0 <= d <= 500]
    if not plausible:
        print(f"FAIL: no plausible LD2410C distance (0..500 cm) in {source}" +
              (f" (found {distances})" if distances else ""))
        return 1
    print(f"PASS: {len(plausible)} LD2410C report(s) from {source} "
          f"(min={min(plausible):.2f} cm, max={max(plausible):.2f} cm)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="LD2410C presence check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check LD2410C moving/still distances from {target}. No port was opened.")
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
