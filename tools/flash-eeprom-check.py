#!/usr/bin/env python3
"""Check internal Flash-page EEPROM emulation from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `FLASH EEPROM` / `EEPROM` lines reporting WRITE, READ or
ERASE operations with an address (hex or decimal) and a value;
PASS when at least one write and one read-back of the same address
with the same value are seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_OP_RE = re.compile(
    r"(?i)\b(?:FLASH\s*EEPROM|EEPROM)\b.*\b(WRITE|READ|ERASE)\b"
    r"[^\n]*?\b(?:addr|address|page)\s*[:=]?\s*(0x[0-9a-fA-F]+|\d+)"
    r"(?:[^\n]*?\b(?:value|data)\s*[:=]?\s*(0x[0-9a-fA-F]+|\d+))?")
_NUM_RE = re.compile(r"^(?:0x[0-9a-fA-F]+|\d+)$")


def _num(token: str) -> int:
    return int(token, 16) if token.lower().startswith("0x") else int(token)


def find_ops(text: str) -> list[tuple[str, int, int | None]]:
    ops = []
    for m in _OP_RE.finditer(text):
        value = _num(m.group(3)) if m.group(3) and _NUM_RE.match(m.group(3)) else None
        ops.append((m.group(1).upper(), _num(m.group(2)), value))
    return ops


def report(ops: list[tuple[str, int, int | None]], source: str) -> int:
    writes = {(addr, val) for op, addr, val in ops if op == "WRITE" and val is not None}
    reads = {(addr, val) for op, addr, val in ops if op == "READ" and val is not None}
    matched = writes & reads
    if not writes:
        print(f"FAIL: no EEPROM WRITE with value in {source}")
        return 1
    if not reads:
        print(f"FAIL: no EEPROM READ with value in {source}")
        return 1
    if not matched:
        print(f"FAIL: no read-back matches a written value in {source} "
              f"(writes={sorted(writes)}, reads={sorted(reads)})")
        return 1
    print(f"PASS: {len(matched)} EEPROM read-back match(es) from {source} "
          f"({len(writes)} write(s), {len(reads)} read(s), "
          f"{sum(1 for op, _, _ in ops if op == 'ERASE')} erase(s))")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Flash-page EEPROM emulation check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check FLASH EEPROM write/read-back from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_ops(text), args.file)

    if not args.port:
        print("ERROR: --port or --file is required (or use --dry-run)", file=sys.stderr)
        return 2

    try:
        import serial
    except ModuleNotFoundError:
        print("ERROR: pyserial is not installed", file=sys.stderr)
        return 2

    try:
        deadline = time.time() + args.duration
        with serial.Serial(args.port, args.baud, timeout=1) as ser:
            chunks = []
            while time.time() < deadline:
                chunk = ser.read(256)
                if chunk:
                    chunks.append(chunk.decode(errors="replace"))
        return report(find_ops("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
