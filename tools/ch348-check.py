#!/usr/bin/env python3
"""Check CH348 8-channel UART echo reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `CH348` lines reporting an ECHO on channel 0..7; PASS when
at least one echo is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time


def find_echoes(text: str) -> list[int]:
    return [int(m.group(1)) for m in re.finditer(
        r"(?i)\bCH348\b.*\b(?:ECHO|RX)\b.*\bchannel\s*(\d+)", text)]


def report(channels: list[int], source: str) -> int:
    plausible = [c for c in channels if 0 <= c <= 7]
    if not plausible:
        print(f"FAIL: no CH348 echo on channel 0..7 in {source}" +
              (f" (found {channels})" if channels else ""))
        return 1
    print(f"PASS: {len(plausible)} CH348 echo(s) from {source} "
          f"(channels: {sorted(set(plausible))})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="CH348 8-channel UART echo check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check CH348 echo channels 0..7 from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_echoes(text), args.file)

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
        return report(find_echoes("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
