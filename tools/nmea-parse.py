#!/usr/bin/env python3
"""Parse NMEA sentences from a serial log (offline) or a live serial port.

Default is dry-run: prints what would be parsed and exits.
--file parses an offline log; --port reads a serial port for --duration.
Reports the number of checksum-valid sentences by type and the first
$GPGGA/$GPRMC position fields. Exit codes: 0 = PASS (>=1 valid sentence),
1 = FAIL (no valid sentences), 2 = ERROR (bad args / port or file error).
"""

import argparse
import sys
import time


def checksum_ok(line: str) -> bool:
    if not line.startswith("$") or "*" not in line:
        return False
    body, cksum = line[1:].split("*", 1)
    try:
        expected = int(cksum.strip(), 16)
    except ValueError:
        return False
    x = 0
    for ch in body:
        x ^= ord(ch)
    return x == expected


def parse(text: str) -> tuple[dict[str, int], list[str]]:
    counts: dict[str, int] = {}
    interesting: list[str] = []
    for raw in text.splitlines():
        line = raw.strip()
        if not line.startswith("$"):
            continue
        if not checksum_ok(line):
            continue
        stype = line[1:6].upper()
        counts[stype] = counts.get(stype, 0) + 1
        if stype in ("GPGGA", "GPRMC", "GNGGA", "GNRMC") and len(interesting) < 2:
            interesting.append(line)
    return counts, interesting


def report(counts: dict[str, int], interesting: list[str], source: str) -> int:
    total = sum(counts.values())
    if total == 0:
        print(f"FAIL: no checksum-valid NMEA sentences in {source}")
        return 1
    print(f"PASS: {total} valid NMEA sentence(s) from {source}: "
          + ", ".join(f"{k}={v}" for k, v in sorted(counts.items())))
    for line in interesting:
        print(f"  {line}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="NMEA sentence parser (offline or serial).")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=9600)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would parse NMEA sentences from {target} and report counts by type. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        counts, interesting = parse(text)
        return report(counts, interesting, args.file)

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
                chunk = ser.read(512)
                if chunk:
                    chunks.append(chunk.decode(errors="replace"))
        counts, interesting = parse("".join(chunks))
        return report(counts, interesting, args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
