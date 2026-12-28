#!/usr/bin/env python3
"""Check a captured WS2812B LED strip frame.

Default is dry-run: prints what would be checked and exits.
--file reads a binary capture; PASS when the byte count is a multiple
of 3 (one GRB byte triple per LED) and at least one LED is present.
Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR (bad args / file error).
"""

import argparse
import sys


def check_frame(path: str, expected_leds: int) -> int:
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except OSError as exc:
        print(f"ERROR: cannot read {path}: {exc}", file=sys.stderr)
        return 2
    if len(data) % 3 != 0:
        print(f"FAIL: {len(data)} byte(s) is not a multiple of 3 "
              f"(GRB per LED) in {path}")
        return 1
    leds = len(data) // 3
    if expected_leds > 0 and leds != expected_leds:
        print(f"FAIL: {leds} LED(s) found, expected {expected_leds} in {path}")
        return 1
    if leds == 0:
        print(f"FAIL: no LED data in {path}")
        return 1
    print(f"PASS: {leds} LED(s), {len(data)} byte(s) in {path}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="WS2812B frame check from a captured binary file.")
    parser.add_argument("--file", help="Binary capture of one strip frame")
    parser.add_argument("--leds", type=int, default=0, help="Expected LED count (0 = any)")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not read a file")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would check WS2812B frame {args.file or '<file>'} "
              f"(byte count multiple of 3{', exactly ' + str(args.leds) + ' LEDs' if args.leds else ''}). "
              "No file was read.")
        return 0

    if not args.file:
        print("ERROR: --file is required (or use --dry-run)", file=sys.stderr)
        return 2

    return check_frame(args.file, args.leds)


if __name__ == "__main__":
    sys.exit(main())
