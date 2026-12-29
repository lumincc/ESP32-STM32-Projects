#!/usr/bin/env python3
"""Check USB keyboard HID boot-protocol reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `KBD` lines reporting an 8-byte boot report with a modifier
byte (0x00..0xFF) and at least one key usage (0x04..0xFF or a named
key); PASS when at least one report with a valid modifier and at
least one key is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_BYTE_RUN_RE = re.compile(
    r"(?:0x[0-9a-fA-F]{2}|[0-9a-fA-F]{2})(?:[\s,]+(?:0x[0-9a-fA-F]{2}|[0-9a-fA-F]{2}))+")
_MOD_RE = re.compile(r"(?i)\b(?:mod(?:ifier)?|mods?)\s*[:=]?\s*(0x[0-9a-fA-F]+|\d+)")
_KEYS_RE = re.compile(r"(?i)\bkeys?\s*[:=]?\s*([0-9A-Za-z_]+(?:[, ]+[0-9A-Za-z_]+)*)")
_STOPWORDS = {"none", "no", "null", "unknown", "ts", "time"}


def _parse_modifier(value: str) -> int | None:
    if value.lower().startswith("0x"):
        if len(value) > 4:
            return None
        modifier = int(value, 16)
    else:
        modifier = int(value)
    return modifier if 0 <= modifier <= 0xFF else None


def _key_from_token(token: str) -> str | None:
    if token.lower().startswith("0x"):
        usage = int(token, 16)
    elif token.isdigit():
        usage = int(token)
    elif token.isalpha() and token.lower() not in _STOPWORDS:
        return token.upper()
    else:
        return None
    return f"0x{usage:02X}" if 0x04 <= usage <= 0xFF else None


def find_reports(text: str) -> list[tuple[int, list[str]]]:
    reports = []
    for line in text.splitlines():
        if not re.search(r"(?i)\bKBD\b", line):
            continue
        run_m = _BYTE_RUN_RE.search(line)
        if run_m:
            byte_tokens = re.findall(r"0x[0-9a-fA-F]{2}|[0-9a-fA-F]{2}", run_m.group(0))
            modifier = int(byte_tokens[0], 16)
            keys = [f"0x{int(t, 16):02X}" for t in byte_tokens[1:]
                    if 0x04 <= int(t, 16) <= 0xFF]
            if keys:
                reports.append((modifier, keys))
            continue
        mod_m = _MOD_RE.search(line)
        keys_m = _KEYS_RE.search(line)
        if not mod_m or not keys_m:
            continue
        modifier = _parse_modifier(mod_m.group(1))
        if modifier is None:
            continue
        keys = [k for token in re.split(r"[, ]+", keys_m.group(1))
                if (k := _key_from_token(token))]
        if keys:
            reports.append((modifier, keys))
    return reports


def report(reports: list[tuple[int, list[str]]], source: str) -> int:
    if not reports:
        print(f"FAIL: no KBD boot report with valid modifier and key in {source}")
        return 1
    all_keys = [key for _, keys in reports for key in keys]
    print(f"PASS: {len(reports)} KBD report(s) from {source} "
          f"({len(all_keys)} key(s), unique: {len(set(all_keys))})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="USB keyboard HID boot-protocol check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check KBD boot-protocol reports from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_reports(text), args.file)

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
        return report(find_reports("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
