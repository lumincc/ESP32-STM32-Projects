#!/usr/bin/env python3
"""Check OBD-II K-Line PID and DTC reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `OBD` lines reporting a PID (0x00..0xFF) with a value,
and DTC codes in P/C/B/U format (e.g. P0301); PASS when at least
one plausible PID report and at least one well-formed DTC (or an
explicit no-DTC report) are seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_PID_RE = re.compile(
    r"(?i)\bOBD\b.*\bPID\s*[:=]?\s*(0x[0-9a-fA-F]+|\d+)"
    r"[^\n]*?\b(?:value|val)\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_DTC_RE = re.compile(r"\b([PCBU])([0-9A-Fa-f]{4})\b")
_NO_DTC_RE = re.compile(r"(?i)\bOBD\b.*\b(?:no\s+dtc|dtc\s*(?:count|num)\s*[:=]?\s*0|0\s+dtc)\b")


def find_reports(text: str) -> tuple[list[tuple[int, float]], list[str], bool]:
    pids: list[tuple[int, float]] = []
    dtcs: list[str] = []
    no_dtc = False
    for line in text.splitlines():
        if not re.search(r"(?i)\b(?:OBD|DTC)\b", line):
            continue
        for m in _PID_RE.finditer(line):
            token = m.group(1)
            pids.append((int(token, 16) if token.lower().startswith("0x") else int(token),
                         float(m.group(2))))
        dtcs.extend(m.group(1).upper() + m.group(2).upper()
                    for m in _DTC_RE.finditer(line))
        no_dtc = no_dtc or bool(_NO_DTC_RE.search(line))
    return pids, dtcs, no_dtc


def report(pids: list[tuple[int, float]], dtcs: list[str], no_dtc: bool, source: str) -> int:
    plausible = [(pid, v) for pid, v in pids if 0 <= pid <= 255]
    if not plausible:
        print(f"FAIL: no plausible OBD PID report (0..255) in {source}" +
              (f" (found {pids})" if pids else ""))
        return 1
    if not dtcs and not no_dtc:
        print(f"FAIL: no DTC report (or explicit no-DTC) in {source}")
        return 1
    print(f"PASS: {len(plausible)} PID report(s), {len(dtcs)} DTC(s) "
          f"({', '.join(sorted(set(dtcs))) or 'none'}) from {source}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="OBD-II K-Line PID/DTC check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check OBD PID/DTC reports from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(*find_reports(text), args.file)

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
        return report(*find_reports("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
