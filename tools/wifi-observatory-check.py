#!/usr/bin/env python3
"""Check Wi-Fi observatory versioned JSON API reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `OBSERVATORY` lines reporting an `/api/v1/` path with a
version (1..9) and an AP count (>= 0); PASS when at least one
plausible `/api/v1/` report and at least one AP count report are
seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_PATH_RE = re.compile(r"(/api/v\d+/[^\s\"']*)")
_VERSION_RE = re.compile(r"(?i)\bversion\s*[:=]?\s*(-?\d+)")
_PATH_VERSION_RE = re.compile(r"/api/v(\d+)/")
_AP_RE = re.compile(r"(?i)\b(?:ap_count|aps?|count)\s*[:=]?\s*(-?\d+)")


def find_reports(text: str) -> tuple[list[tuple[int, int]], set[str]]:
    reports = []
    paths = set()
    for line in text.splitlines():
        if not re.search(r"(?i)\bOBSERVATORY\b", line):
            continue
        path_m = _PATH_RE.search(line)
        if path_m:
            paths.add(path_m.group(1))
        version_m = _VERSION_RE.search(line)
        if version_m:
            version = int(version_m.group(1))
        elif path_m and (pv := _PATH_VERSION_RE.search(path_m.group(1))):
            version = int(pv.group(1))
        else:
            version = None
        ap_m = _AP_RE.search(line)
        ap_count = int(ap_m.group(1)) if ap_m else None
        if version is not None and 1 <= version <= 9 and ap_count is not None and ap_count >= 0:
            reports.append((version, ap_count))
    return reports, paths


def report(reports: list[tuple[int, int]], paths: set[str], source: str) -> int:
    if not any(p.startswith("/api/v1/") for p in paths):
        print(f"FAIL: no OBSERVATORY /api/v1/ report in {source}")
        return 1
    if not reports:
        print(f"FAIL: no OBSERVATORY version/AP count report in {source}")
        return 1
    print(f"PASS: {len(reports)} report(s) from {source} "
          f"(paths: {', '.join(sorted(paths))})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Wi-Fi observatory API check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check OBSERVATORY /api/v1/ reports from {target}. No port was opened.")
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
