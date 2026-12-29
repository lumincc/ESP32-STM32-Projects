#!/usr/bin/env python3
"""Check CTAP 2.1 HID frames from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `CTAP` lines reporting a frame type (init / ping /
keepalive / cancel / error / response) with a channel (hex or
decimal) and a length (0..1024 bytes); PASS when at least one
plausible frame is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_FRAME_RE = re.compile(
    r"(?i)\bCTAP\b.*\b(?:frame\s*[:=]?\s*|type\s*[:=]?\s*)?"
    r"(init|ping|keepalive|cancel|error|response)\b"
    r"[^\n]*?\b(?:channel|chan)\s*[:=]?\s*(0x[0-9a-fA-F]+|\d+)"
    r"(?:[^\n]*?\blength\s*[:=]?\s*(\d+))?")


def find_frames(text: str) -> list[tuple[str, int, int | None]]:
    frames = []
    for m in _FRAME_RE.finditer(text):
        channel = int(m.group(2), 16) if m.group(2).lower().startswith("0x") else int(m.group(2))
        length = int(m.group(3)) if m.group(3) else None
        frames.append((m.group(1).lower(), channel, length))
    return frames


def report(frames: list[tuple[str, int, int | None]], source: str) -> int:
    plausible = [f for f in frames if f[2] is None or 0 <= f[2] <= 1024]
    if not plausible:
        print(f"FAIL: no plausible CTAP frame in {source}" +
              (f" (found {frames})" if frames else ""))
        return 1
    types = sorted({t for t, _, _ in plausible})
    print(f"PASS: {len(plausible)} CTAP frame(s) from {source} (types={types})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="CTAP 2.1 HID frame check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check CTAP frames (length 0..1024) from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_frames(text), args.file)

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
        return report(find_frames("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
