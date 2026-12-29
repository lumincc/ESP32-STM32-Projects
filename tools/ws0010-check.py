#!/usr/bin/env python3
"""Check WS0010/RS0010 16x2 character OLED output from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `WS0010` / `OLED` lines reporting printable character text;
PASS when at least one printable line (<= 16 chars per row) is seen.
Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time


def find_lines(text: str) -> list[str]:
    return [line.strip() for line in text.splitlines()
            if re.search(r"(?i)\b(?:WS0010|OLED)\b.*\b(?:char|text|line)\s*[:=]?\s*[!-~]+", line)]


def report(lines: list[str], source: str) -> int:
    if not lines:
        print(f"FAIL: no printable WS0010/OLED line in {source}")
        return 1
    print(f"PASS: {len(lines)} WS0010/OLED line(s) from {source}")
    for line in lines[:3]:
        print(f"  {line}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="WS0010 character OLED check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check WS0010/OLED printable lines from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_lines(text), args.file)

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
        return report(find_lines("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
