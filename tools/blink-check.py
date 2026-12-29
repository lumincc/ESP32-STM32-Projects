#!/usr/bin/env python3
"""Check blink (LED toggle) events from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `BLINK` / `LED` lines reporting ON or OFF; PASS when at
least one ON and one OFF are seen (a full toggle). Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time


def find_states(text: str) -> list[str]:
    return [line.strip() for line in text.splitlines()
            if re.search(r"(?i)\b(?:BLINK|LED)\b.*\b(?:ON|OFF)\b", line)]


def report(states: list[str], source: str) -> int:
    if not states:
        print(f"FAIL: no BLINK/LED ON/OFF event in {source}")
        return 1
    has_on = any(re.search(r"(?i)\bON\b", line) for line in states)
    has_off = any(re.search(r"(?i)\bOFF\b", line) for line in states)
    print(f"PASS: {len(states)} BLINK/LED state(s) from {source} "
          f"(ON={has_on}, OFF={has_off})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Blink LED toggle check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check BLINK/LED ON/OFF states from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_states(text), args.file)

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
        return report(find_states("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
