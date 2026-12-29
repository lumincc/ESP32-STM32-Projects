#!/usr/bin/env python3
"""Check Art-Net single-universe reception and DMX512 output from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `ARTNET` lines reporting a universe (0..15) with a channel
count (1..512), and `DMX` lines reporting a frame with a channel
count (1..512) and optional BREAK / MAB timing; PASS when at least
one plausible universe report and at least one plausible DMX frame
are seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_ARTNET_RE = re.compile(
    r"(?i)\bARTNET\b.*\buniverse\s*[:=]?\s*(\d+)"
    r"(?:[^\n]*?\b(?:channels?|count)\s*[:=]?\s*(\d+))?")
_DMX_RE = re.compile(
    r"(?i)\bDMX\b.*\b(?:frame|channels?|count)\b[^\n]*?"
    r"(?:channels?\s*[:=]?\s*|count\s*[:=]?\s*|frame\s*[:=]?\s*)?(\d+)")


def find_reports(text: str) -> tuple[list[tuple[int, int | None]], list[int]]:
    universes = []
    for m in _ARTNET_RE.finditer(text):
        count = int(m.group(2)) if m.group(2) else None
        universes.append((int(m.group(1)), count))
    frames = [int(m.group(1)) for m in _DMX_RE.finditer(text)]
    return universes, frames


def report(universes: list[tuple[int, int | None]], frames: list[int], source: str) -> int:
    plausible_u = [(u, c) for u, c in universes if 0 <= u <= 15 and (c is None or 1 <= c <= 512)]
    plausible_f = [f for f in frames if 1 <= f <= 512]
    if not plausible_u:
        print(f"FAIL: no plausible ARTNET universe report (0..15, 1..512 channels) in {source}" +
              (f" (found {universes})" if universes else ""))
        return 1
    if not plausible_f:
        print(f"FAIL: no plausible DMX frame (1..512 channels) in {source}" +
              (f" (found {frames})" if frames else ""))
        return 1
    print(f"PASS: {len(plausible_u)} ARTNET universe report(s), "
          f"{len(plausible_f)} DMX frame(s) from {source} "
          f"(universes={sorted({u for u, _ in plausible_u})})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Art-Net / DMX512 check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check ARTNET universe and DMX512 frames from {target}. No port was opened.")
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
