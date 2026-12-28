#!/usr/bin/env python3
"""Validate a captured LoRa (SX1262) frame without hardware.

Default is dry-run: prints the expected frame shape and exits.
--file reads a hex capture and checks length / magic header.
A LoRa payload is opaque, so only shape (length, leading magic bytes)
is checked, not radio content. Exit codes: 0 = OK, 1 = FAIL,
2 = ERROR (bad args / missing file).
"""

import argparse
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description="LoRa frame shape check (no hardware).")
    parser.add_argument("--file", help="Hex capture file (whitespace-separated bytes)")
    parser.add_argument("--expected-len", type=int, default=32, help="Expected frame length in bytes")
    parser.add_argument("--magic", default="AA55", help="Expected leading bytes as hex, e.g. AA55")
    parser.add_argument("--dry-run", action="store_true", help="Print expected shape; do not read any file")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would check LoRa frame: length {args.expected_len} bytes, leading magic {args.magic}. No file was read.")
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
    try:
        magic = bytes(int(args.magic[i:i + 2], 16) for i in range(0, len(args.magic), 2))
    except ValueError:
        print(f"ERROR: --magic must be hex pairs", file=sys.stderr)
        return 2
    if data[:len(magic)] != magic:
        print(f"FAIL: leading bytes {data[:len(magic)].hex().upper()} != magic {args.magic.upper()}")
        return 1
    print(f"OK: frame length {len(data)}, magic {args.magic.upper()} present")
    return 0


if __name__ == "__main__":
    sys.exit(main())
