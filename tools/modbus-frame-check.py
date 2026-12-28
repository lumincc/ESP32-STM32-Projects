#!/usr/bin/env python3
"""Check a captured Modbus RTU frame (W5500 gateway).

Default is dry-run: prints what would be checked and exits.
--file reads a binary capture; PASS when the frame is at least 4
bytes (address + function + CRC) and the trailing two bytes match
a CRC-16 Modbus checksum of the preceding bytes. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / file error).
"""

import argparse
import sys


def crc_modbus(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def check_frame(path: str) -> int:
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except OSError as exc:
        print(f"ERROR: cannot read {path}: {exc}", file=sys.stderr)
        return 2
    if len(data) < 4:
        print(f"FAIL: {len(data)} byte(s) < 4 (address+function+CRC) in {path}")
        return 1
    calc = crc_modbus(data[:-2])
    stored = data[-2] | (data[-1] << 8)
    if calc != stored:
        print(f"FAIL: CRC mismatch in {path}: calculated 0x{calc:04x}, "
              f"stored 0x{stored:04x}")
        return 1
    print(f"PASS: {len(data)} byte(s), address 0x{data[0]:02x}, "
          f"function 0x{data[1]:02x}, CRC 0x{calc:04x} in {path}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Modbus RTU frame check from a captured binary file.")
    parser.add_argument("--file", help="Binary capture of one Modbus RTU frame")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not read a file")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would check Modbus RTU frame {args.file or '<file>'} "
              "(>=4 byte(s), CRC-16 Modbus). No file was read.")
        return 0

    if not args.file:
        print("ERROR: --file is required (or use --dry-run)", file=sys.stderr)
        return 2

    return check_frame(args.file)


if __name__ == "__main__":
    sys.exit(main())
