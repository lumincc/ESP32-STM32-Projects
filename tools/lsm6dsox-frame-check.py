#!/usr/bin/env python3
"""Validate LSM6DSOX BLE notify frames (CRC-16) without hardware.

Default is dry-run: prints the expected shape and exits.
--file reads a hex capture: payload bytes followed by 2 CRC bytes.
The CRC variant is selectable (--crc ccitt|modbus, default ccitt:
poly 0x1021, init 0xFFFF; modbus: poly 0x8005 reflected, init 0xFFFF).
Exit codes: 0 = OK, 1 = FAIL, 2 = ERROR.
"""

import argparse
import sys


def crc_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def crc_modbus(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def main() -> int:
    parser = argparse.ArgumentParser(description="LSM6DSOX BLE notify frame CRC-16 check.")
    parser.add_argument("--file", help="Hex capture: payload bytes + 2 CRC bytes")
    parser.add_argument("--crc", choices=["ccitt", "modbus"], default="ccitt")
    parser.add_argument("--dry-run", action="store_true", help="Print expected shape; do not read any file")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would check LSM6DSOX frame: payload + CRC-16 ({args.crc}). No file was read.")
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

    if len(data) < 3:
        print(f"FAIL: frame too short ({len(data)} bytes)")
        return 1
    payload, stored = data[:-2], data[-2:]
    calc = crc_ccitt(payload) if args.crc == "ccitt" else crc_modbus(payload)
    stored_val = int.from_bytes(stored, "big")
    if calc != stored_val:
        print(f"FAIL: CRC-16/{args.crc} computed {calc:04x} != stored {stored_val:04x}")
        return 1
    print(f"OK: CRC-16/{args.crc} {calc:04x} matches, payload {len(payload)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
