#!/usr/bin/env python3
"""Check I2C transmit reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `I2C` lines reporting a TX/RX transfer at an address;
PASS when at least one plausible address (0x00..0x7F) is seen.
Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time


def find_addresses(text: str) -> list[int]:
    return [int(m.group(1), 16) for m in re.finditer(
        r"(?i)\bI2C\b.*\b(?:TX|RX)\b.*\baddr\s*[:=]?\s*(0x[0-9a-fA-F]{1,2}|[0-9a-fA-F]{1,2})",
        text)]


def report(addresses: list[int], source: str) -> int:
    plausible = [a for a in addresses if 0 <= a <= 0x7F]
    if not plausible:
        print(f"FAIL: no plausible I2C address (0x00..0x7F) in {source}" +
              (f" (found {[hex(a) for a in addresses]})" if addresses else ""))
        return 1
    print(f"PASS: {len(plausible)} I2C transfer(s) from {source} "
          f"(addresses: {sorted(set(hex(a) for a in plausible))})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="I2C transmit check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check I2C transfers (address 0x00..0x7F) from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_addresses(text), args.file)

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
        return report(find_addresses("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
