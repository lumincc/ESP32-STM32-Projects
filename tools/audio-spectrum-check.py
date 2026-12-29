#!/usr/bin/env python3
"""Check audio spectrum dB reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `SPECTRUM` lines reporting a bin index (0..511), a
frequency in Hz (0..8000), and a dB amplitude (-120..0); PASS when
at least one plausible (bin, freq_hz, db) triple is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_BIN_RE = re.compile(r"(?i)\bbin(?:_index)?\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_FREQ_RE = re.compile(
    r"(?i)\b(?:freq(?:_hz)?|frequency(?:_hz)?|hz)\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_DB_RE = re.compile(
    r"(?i)\b(?:db|dbm|level_db|amplitude_db|amp_db)\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_NUM_RE = re.compile(r"-?\d+(?:\.\d+)?")


def _plausible(bin_value: float, freq_hz: float, db: float) -> bool:
    return (bin_value.is_integer() and 0 <= bin_value <= 511
            and 0 <= freq_hz <= 8000 and -120 <= db <= 0)


def find_reports(text: str) -> list[tuple[int, float, float]]:
    reports = []
    for line in text.splitlines():
        if not re.search(r"(?i)\bSPECTRUM\b", line):
            continue
        bin_m = _BIN_RE.search(line)
        freq_m = _FREQ_RE.search(line)
        db_m = _DB_RE.search(line)
        if bin_m and freq_m and db_m:
            values = (float(bin_m.group(1)), float(freq_m.group(1)),
                      float(db_m.group(1)))
        else:
            nums = _NUM_RE.findall(line)
            if len(nums) < 3:
                continue
            values = (float(nums[0]), float(nums[1]), float(nums[2]))
        if _plausible(*values):
            reports.append((int(values[0]), values[1], values[2]))
    return reports


def report(reports: list[tuple[int, float, float]], source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible SPECTRUM bin/freq/dB report in {source}")
        return 1
    bins = [r[0] for r in reports]
    dbs = [r[2] for r in reports]
    print(f"PASS: {len(reports)} SPECTRUM report(s) from {source} "
          f"(bins: {min(bins)}..{max(bins)}, dB: {min(dbs)}..{max(dbs)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Audio spectrum dB check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check SPECTRUM bin/freq/dB reports from {target}. No port was opened.")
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
