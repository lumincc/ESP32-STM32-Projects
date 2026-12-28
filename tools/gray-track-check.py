#!/usr/bin/env python3
"""Check gray-track FSM state transitions from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `TRACK` lines naming one of six states (straight, left,
right, sharp-left, sharp-right, lost); PASS when at least one
transition is seen and no unknown state appears. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

STATES = {"straight", "left", "right", "sharp-left", "sharp-right", "lost"}


def find_states(text: str) -> tuple[list[str], list[str]]:
    seen: list[str] = []
    unknown: list[str] = []
    for line in text.splitlines():
        if not re.search(r"(?i)\bTRACK\b", line):
            continue
        for token in re.findall(r"[a-zA-Z][a-zA-Z-]*", line):
            low = token.lower()
            if low in STATES:
                seen.append(low)
            elif low not in ("track", "state", "to", "from", "car"):
                unknown.append(token)
    return seen, unknown


def report(seen: list[str], unknown: list[str], source: str) -> int:
    if not seen:
        print(f"FAIL: no TRACK state transitions in {source}")
        return 1
    if unknown:
        print(f"FAIL: unknown TRACK state tokens in {source}: {unknown}")
        return 1
    print(f"PASS: {len(seen)} TRACK transition(s) from {source} ({', '.join(sorted(set(seen)))})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Gray-track FSM state check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check TRACK states ({', '.join(sorted(STATES))}) from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        seen, unknown = find_states(text)
        return report(seen, unknown, args.file)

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
        seen, unknown = find_states("".join(chunks))
        return report(seen, unknown, args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
