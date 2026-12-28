#!/usr/bin/env python3
"""Validate a captured UC1609 framebuffer without hardware.

Default is dry-run: prints the expected frame shape and exits.
--file reads a hex capture and checks the 192x64 framebuffer size
(192*64/8 = 1536 bytes) and, optionally, that all bytes are in range.
Exit codes: 0 = OK, 1 = FAIL (shape mismatch), 2 = ERROR (bad args / missing file).
"""

import argparse
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description="UC1609 192x64 framebuffer shape check.")
    parser.add_argument("--file", help="Hex capture file (whitespace-separated bytes)")
    parser.add_argument("--width", type=int, default=192)
    parser.add_argument("--height", type=int, default=64)
    parser.add_argument("--dry-run", action="store_true", help="Print expected shape; do not read any file")
    args = parser.parse_args()

    expected = args.width * args.height // 8

    if args.dry_run:
        print(f"[dry-run] Would check UC1609 framebuffer: {args.width}x{args.height} = {expected} bytes. No file was read.")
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

    if len(data) != expected:
        print(f"FAIL: framebuffer length {len(data)} != expected {expected} ({args.width}x{args.height}/8)")
        return 1
    print(f"OK: framebuffer {len(data)} bytes for {args.width}x{args.height}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
