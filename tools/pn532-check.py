#!/usr/bin/env python3
"""Check PN532 NFC card UID reads from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `PN532` lines reporting a UID (hex bytes); PASS when at
least one UID of 4..10 bytes is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time


def find_uids(text: str) -> list[str]:
    return [m.group(1).strip() for m in re.finditer(
        r"(?i)\bPN532\b.*\bUID\s*[:=]?\s*([0-9a-fA-F:\s]{8,})", text)]


def report(uids: list[str], source: str) -> int:
    valid = [u for u in uids if 4 <= len(u.replace(":", "").replace(" ", "")) // 2 <= 10]
    if not valid:
        print(f"FAIL: no valid PN532 UID (4..10 bytes) in {source}" +
              (f" (found {uids})" if uids else ""))
        return 1
    print(f"PASS: {len(valid)} PN532 UID(s) from {source} "
          f"(unique: {len(set(u.upper() for u in valid))})")
    for uid in valid[:3]:
        print(f"  {uid}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="PN532 card UID check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check PN532 UIDs (4..10 byte(s)) from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_uids(text), args.file)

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
        return report(find_uids("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
