#!/usr/bin/env python3
"""Collect ADC sample values from a board's serial output.

Default is dry-run. Real mode reads a serial port for --duration seconds
or parses an offline serial log with --file. Lines matching
`ADC ... <integer>` are collected; PASS when at least one sample is seen.
Exit codes: 0 = PASS (samples found), 1 = FAIL (no samples),
2 = ERROR (bad arguments / port or file cannot be opened).
"""

import argparse
import re
import sys
import time


def parse_samples(text: str) -> list[int]:
    return [int(m.group(1)) for m in re.finditer(r"(?i)ADC[^0-9]*(\d+)", text)]


def report(samples: list[int], source: str) -> int:
    if not samples:
        print(f"FAIL: no ADC samples in {source}")
        return 1
    print(f"PASS: {len(samples)} ADC sample(s) from {source} "
          f"(min={min(samples)}, max={max(samples)}, mean={sum(samples) / len(samples):.1f})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="ADC sample collection from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=5.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would collect ADC samples from {target} and report min/max/mean. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(parse_samples(text), args.file)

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
        return report(parse_samples("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
