#!/usr/bin/env python3
"""Check multi-sensor DS18B20 ROM search from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `DS18B20` lines reporting a ROM code (8 bytes, family 0x28)
with a temperature; PASS when at least two distinct sensors are
found, each with a plausible temperature (-40..85 C). Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time


def find_sensors(text: str) -> dict[str, float]:
    sensors: dict[str, float] = {}
    for m in re.finditer(
            r"(?i)\bDS18B20\b.*\bROM\s*[:=]?\s*(28[0-9a-fA-F]{14})[^\n]*?"
            r"(-?\d+(?:\.\d+)?)\s*C", text):
        sensors[m.group(1).upper()] = float(m.group(2))
    return sensors


def report(sensors: dict[str, float], source: str) -> int:
    plausible = {rom: t for rom, t in sensors.items() if -40 <= t <= 85}
    if len(plausible) < 2:
        print(f"FAIL: need >= 2 DS18B20 sensors with plausible temp "
              f"(-40..85 C) in {source} (found {len(plausible)})")
        return 1
    print(f"PASS: {len(plausible)} DS18B20 sensor(s) from {source}")
    for rom, temp in sorted(plausible.items()):
        print(f"  ROM {rom} = {temp:.2f} C")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Multi-sensor DS18B20 ROM check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check DS18B20 ROM search (>=2 sensors) from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_sensors(text), args.file)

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
        return report(find_sensors("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
