#!/usr/bin/env python3
"""Validate a captured OV3660 MJPEG frame without hardware.

Default is dry-run: prints the expected shape and exits.
--file reads a hex capture and checks the JPEG markers (SOI FF D8
at start, EOI FF D9 at end) and a minimum frame length.
Exit codes: 0 = OK, 1 = FAIL, 2 = ERROR.
"""

import argparse
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description="OV3660 MJPEG frame marker check.")
    parser.add_argument("--file", help="Hex capture file (whitespace-separated bytes)")
    parser.add_argument("--min-len", type=int, default=100, help="Minimum frame length in bytes")
    parser.add_argument("--dry-run", action="store_true", help="Print expected shape; do not read any file")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would check OV3660 MJPEG frame: SOI FF D8, EOI FF D9, >= {args.min_len} bytes. No file was read.")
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

    if len(data) < args.min_len:
        print(f"FAIL: frame length {len(data)} < minimum {args.min_len}")
        return 1
    if data[:2] != b"\xff\xd8":
        print(f"FAIL: missing JPEG SOI (got {data[:2].hex().upper()})")
        return 1
    if data[-2:] != b"\xff\xd9":
        print(f"FAIL: missing JPEG EOI (got {data[-2:].hex().upper()})")
        return 1
    print(f"OK: MJPEG frame {len(data)} bytes, SOI/EOI present")
    return 0


if __name__ == "__main__":
    sys.exit(main())
