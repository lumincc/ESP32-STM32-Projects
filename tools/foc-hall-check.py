#!/usr/bin/env python3
"""Check FOC Hall-motor loop telemetry from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `FOC` lines reporting loop rates (20kHz / 1kHz / 200Hz)
and hall states; PASS when all three rates appear. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time


def find_rates(text: str) -> set[str]:
    found = set()
    for line in text.splitlines():
        if re.search(r"(?i)\bFOC\b", line):
            for rate in ("20kHz", "1kHz", "200Hz"):
                if rate.lower() in line.lower():
                    found.add(rate)
    return found


def report(rates: set[str], source: str) -> int:
    if rates == {"20kHz", "1kHz", "200Hz"}:
        print(f"PASS: all three FOC loop rates seen in {source}")
        return 0
    print(f"FAIL: FOC loop rates seen in {source}: {sorted(rates) or '(none)'}")
    return 1


def main() -> int:
    parser = argparse.ArgumentParser(description="FOC Hall-motor loop-rate check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check FOC loop rates (20kHz/1kHz/200Hz) from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_rates(text), args.file)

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
        return report(find_rates("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
