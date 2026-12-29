#!/usr/bin/env python3
"""Check µprint G-code streaming and M73 progress from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `UPRINT` lines reporting G-code (G0..G999) or M73 progress
(0..100 %), plus print state transitions (start/pause/resume/cancel);
PASS when at least one G-code line and at least one plausible M73
progress value are seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_GCODE_RE = re.compile(r"(?i)\bUPRINT\b.*\bG(\d{1,3})\b")
_M73_RE = re.compile(r"(?i)\bUPRINT\b.*\bM73\b[^\n]*?\bP\s*(\d+(?:\.\d+)?)")
_STATE_RE = re.compile(r"(?i)\bUPRINT\b.*\bstate\s*[:=]?\s*(start|pause|resume|cancel|printing|paused|done)\b")


def find_reports(text: str) -> tuple[list[int], list[float], list[str]]:
    gcodes = [int(m.group(1)) for m in _GCODE_RE.finditer(text)]
    progress = [float(m.group(1)) for m in _M73_RE.finditer(text)]
    states = [m.group(1).lower() for m in _STATE_RE.finditer(text)]
    return gcodes, progress, states


def report(gcodes: list[int], progress: list[float], states: list[str], source: str) -> int:
    plausible_g = [g for g in gcodes if 0 <= g <= 999]
    plausible_p = [p for p in progress if 0 <= p <= 100]
    if not plausible_g:
        print(f"FAIL: no UPRINT G-code line in {source}" +
              (f" (found {gcodes})" if gcodes else ""))
        return 1
    if not plausible_p:
        print(f"FAIL: no plausible M73 progress (0..100 %) in {source}" +
              (f" (found {progress})" if progress else ""))
        return 1
    print(f"PASS: {len(plausible_g)} G-code line(s), "
          f"{len(plausible_p)} M73 progress report(s) "
          f"(max={max(plausible_p):.1f} %), states={sorted(set(states)) or ['unspecified']} from {source}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="µprint G-code / M73 progress check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check UPRINT G-code and M73 progress from {target}. No port was opened.")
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
