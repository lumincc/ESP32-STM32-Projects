#!/usr/bin/env python3
"""Validate a captured ST7789 color framebuffer without hardware.

Default is dry-run: prints the expected frame shape and exits.
--file reads a hex capture and checks the RGB565 framebuffer size
(width*height*2 bytes). Defaults are 240x240 (ST7789 240x240).
Exit codes: 0 = OK, 1 = FAIL, 2 = ERROR.
"""

import argparse
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description="ST7789 RGB565 framebuffer shape check.")
    parser.add_argument("--file", help="Hex capture file (whitespace-separated bytes)")
    parser.add_argument("--width", type=int, default=240)
    parser.add_argument("--height", type=int, default=240)
    parser.add_argument("--dry-run", action="store_true", help="Print expected shape; do not read any file")
    args = parser.parse_args()

    expected = args.width * args.height * 2

    if args.dry_run:
        print(f"[dry-run] Would check ST7789 framebuffer: {args.width}x{args.height} RGB565 = {expected} bytes. No file was read.")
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
        print(f"FAIL: framebuffer length {len(data)} != expected {expected} ({args.width}x{args.height} RGB565)")
        return 1
    print(f"OK: framebuffer {len(data)} bytes for {args.width}x{args.height} RGB565")
    return 0


if __name__ == "__main__":
    sys.exit(main())
