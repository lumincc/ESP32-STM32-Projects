#!/usr/bin/env python3
"""Check a captured OLED (SSD1306 128x64) framebuffer.

Default is dry-run: prints what would be checked and exits.
--file reads a binary capture; PASS when the byte count is exactly
1024 (128 columns x 8 pages of 1-bit pixels). --width/--height
override the expected geometry. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / file error).
"""

import argparse
import sys


def check_frame(path: str, width: int, height: int) -> int:
    expected = width * (height // 8)
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except OSError as exc:
        print(f"ERROR: cannot read {path}: {exc}", file=sys.stderr)
        return 2
    if len(data) != expected:
        print(f"FAIL: {len(data)} byte(s), expected {expected} "
              f"({width}x{height} 1-bit framebuffer) in {path}")
        return 1
    print(f"PASS: {len(data)} byte(s) = {width}x{height} 1-bit framebuffer in {path}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="OLED framebuffer check from a captured binary file.")
    parser.add_argument("--file", help="Binary capture of one framebuffer")
    parser.add_argument("--width", type=int, default=128, help="Framebuffer width in columns")
    parser.add_argument("--height", type=int, default=64, help="Framebuffer height in pixels (multiple of 8)")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not read a file")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would check OLED framebuffer {args.file or '<file>'} "
              f"({args.width}x{args.height} = {args.width * (args.height // 8)} byte(s)). "
              "No file was read.")
        return 0

    if not args.file:
        print("ERROR: --file is required (or use --dry-run)", file=sys.stderr)
        return 2

    if args.height % 8 != 0:
        print("ERROR: --height must be a multiple of 8", file=sys.stderr)
        return 2

    return check_frame(args.file, args.width, args.height)


if __name__ == "__main__":
    sys.exit(main())
