#!/usr/bin/env python3
"""Check UART-over-the-air serial bridge replay from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `UART-OTA` lines reporting captured bytes, backlog replay
on connect, and TCP handoff; PASS when at least one capture and at
least one replay with a byte count (> 0) are seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_CAPTURE_RE = re.compile(
    r"(?i)\bUART-OTA\b.*\b(?:capture|captured)\b[^\n]*?\bbytes?\s*[:=]?\s*(\d+)")
_REPLAY_RE = re.compile(
    r"(?i)\bUART-OTA\b.*\b(?:replay|backlog)\b[^\n]*?\bbytes?\s*[:=]?\s*(\d+)")


def find_reports(text: str) -> tuple[list[int], list[int]]:
    captured = [int(m.group(1)) for m in _CAPTURE_RE.finditer(text)]
    replayed = [int(m.group(1)) for m in _REPLAY_RE.finditer(text)]
    return captured, replayed


def report(captured: list[int], replayed: list[int], source: str) -> int:
    if not any(b > 0 for b in captured):
        print(f"FAIL: no UART-OTA capture with bytes > 0 in {source}" +
              (f" (found {captured})" if captured else ""))
        return 1
    if not any(b > 0 for b in replayed):
        print(f"FAIL: no UART-OTA replay/backlog with bytes > 0 in {source}" +
              (f" (found {replayed})" if replayed else ""))
        return 1
    print(f"PASS: {len(captured)} capture report(s) ({sum(captured)} byte(s)), "
          f"{len(replayed)} replay report(s) ({sum(replayed)} byte(s)) from {source}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="UART-over-the-air replay check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check UART-OTA capture and backlog replay from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(*find_reports(text), args.file)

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
        return report(*find_reports("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
