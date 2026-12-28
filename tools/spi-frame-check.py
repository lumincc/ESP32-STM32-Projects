#!/usr/bin/env python3
"""Validate a captured SPI frame (e.g. PMW3901 data frame) without hardware.

Default is dry-run: prints the expected frame shape and exits.
--file reads a hex capture and checks length / leading byte; --check-mode
requires the frame to start with 0x00 (PMW3901 data frame). Exit codes:
0 = OK, 1 = FAIL (shape mismatch), 2 = ERROR (bad args / missing file).
"""

import argparse
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description="SPI frame shape check (no hardware).")
    parser.add_argument("--file", help="Hex capture file (whitespace-separated bytes)")
    parser.add_argument("--expected-len", type=int, default=12, help="Expected frame length in bytes")
    parser.add_argument("--check-mode", action="store_true", help="Require first byte 0x00 (PMW3901 data frame)")
    parser.add_argument("--dry-run", action="store_true", help="Print expected shape; do not read any file")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would check SPI frame: length {args.expected_len} bytes"
              f"{', first byte 0x00' if args.check_mode else ''}. No file was read.")
        return 0

    if not args.file:
        print("ERROR: --file is required (or use --dry-run)", file=sys.stderr)
        return 2

    try:
        with open(args.file, encoding="utf-8") as fh:
            text = fh.read()
    except OSError as exc:
        print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
        return 2

    try:
        data = bytes(int(tok, 16) for tok in text.split())
    except ValueError:
        print(f"FAIL: {args.file} is not hex bytes", file=sys.stderr)
        return 1

    if len(data) != args.expected_len:
        print(f"FAIL: frame length {len(data)} != expected {args.expected_len}")
        return 1
    if args.check_mode and data[0] != 0x00:
        print(f"FAIL: first byte 0x{data[0]:02x} != 0x00 (PMW3901 data frame)")
        return 1
    print(f"OK: frame length {len(data)}, first byte 0x{data[0]:02x}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
