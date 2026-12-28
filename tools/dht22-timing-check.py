#!/usr/bin/env python3
"""Check a DHT22 pulse-timing capture against the 40-bit protocol.

Default is dry-run: prints the expected timing shape and exits.
--file reads a whitespace-separated list of pulse durations in
microseconds (one per bit). A valid capture has 40 pulses; each
pulse is classified as 0 (< 40us) or 1 (>= 40us); the last byte
is a checksum (sum of first 4 bytes & 0xFF). Exit codes:
0 = OK, 1 = FAIL, 2 = ERROR.
"""

import argparse
import sys


def decode(pulses: list[float]) -> tuple[int, int, int, int, int] | None:
    if len(pulses) != 40:
        return None
    bits = [1 if p >= 40 else 0 for p in pulses]
    vals = []
    for i in range(5):
        byte = 0
        for j in range(8):
            byte = (byte << 1) | bits[i * 8 + j]
        vals.append(byte)
    if (vals[0] + vals[1] + vals[2] + vals[3]) & 0xFF != vals[4]:
        return None
    return tuple(vals)


def main() -> int:
    parser = argparse.ArgumentParser(description="DHT22 pulse-timing capture check.")
    parser.add_argument("--file", help="Whitespace-separated pulse durations in microseconds")
    parser.add_argument("--dry-run", action="store_true", help="Print expected shape; do not read any file")
    args = parser.parse_args()

    if args.dry_run:
        print("[dry-run] Would check DHT22 capture: 40 pulses, threshold 40us, checksum = (b0+b1+b2+b3) & 0xFF. No file was read.")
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
        pulses = [float(tok) for tok in text.split()]
    except ValueError:
        print(f"FAIL: {args.file} is not numeric pulse durations", file=sys.stderr)
        return 1

    if len(pulses) != 40:
        print(f"FAIL: {len(pulses)} pulses != expected 40")
        return 1
    vals = decode(pulses)
    if vals is None:
        print("FAIL: checksum mismatch")
        return 1
    humidity = (vals[0] << 8 | vals[1]) / 10.0
    temp = ((vals[2] & 0x7F) << 8 | vals[3]) / 10.0 * (-1 if vals[2] & 0x80 else 1)
    print(f"OK: humidity={humidity:.1f}%, temperature={temp:.1f} C, checksum={vals[4]:02x}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
