#!/usr/bin/env python3
"""Validate a captured CAN frame (classic, up to 8 data bytes).

Default is dry-run: prints the expected shape and exits.
--file reads a hex capture: first bytes are the arbitration ID
(big-endian), followed by a length byte, then data bytes.
Checks: ID within 11-bit or 29-bit range, length <= 8, data
length matches. Exit codes: 0 = OK, 1 = FAIL, 2 = ERROR.
"""

import argparse
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description="CAN classic frame shape check.")
    parser.add_argument("--file", help="Hex capture: ID bytes, length byte, data bytes")
    parser.add_argument("--id-len", type=int, default=2, help="ID byte count (2 = 11-bit, 4 = 29-bit)")
    parser.add_argument("--dry-run", action="store_true", help="Print expected shape; do not read any file")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would check CAN frame: {args.id_len}-byte ID, length byte, up to 8 data bytes. No file was read.")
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

    if len(data) < args.id_len + 1:
        print(f"FAIL: frame too short ({len(data)} bytes)")
        return 1
    id_bytes = data[:args.id_len]
    length = data[args.id_len]
    payload = data[args.id_len + 1:]
    max_id = 0x7FF if args.id_len == 2 else 0x1FFFFFFF
    if int.from_bytes(id_bytes, "big") > max_id:
        print(f"FAIL: ID {id_bytes.hex().upper()} exceeds {args.id_len}-byte range")
        return 1
    if length > 8:
        print(f"FAIL: length {length} > 8")
        return 1
    if len(payload) != length:
        print(f"FAIL: data length {len(payload)} != declared {length}")
        return 1
    print(f"OK: CAN ID {id_bytes.hex().upper()}, length {length}, data {payload.hex().upper()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
