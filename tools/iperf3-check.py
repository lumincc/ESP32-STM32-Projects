#!/usr/bin/env python3
"""Check iperf3 client results from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `IPERF3` lines reporting a direction (forward/reverse),
parallel stream count (1..8), and a bandwidth value with a unit
(Kbits/sec, Mbits/sec or Gbits/sec); PASS when at least one result
with a plausible bandwidth (> 0) is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_BW_RE = re.compile(
    r"(?i)\bIPERF3\b.*\b(?:bandwidth|bitrate|rate)\s*[:=]?\s*"
    r"(\d+(?:\.\d+)?)\s*(Kbits|Mbits|Gbits)/sec\b")
_DIR_RE = re.compile(r"(?i)\bIPERF3\b.*\b(direction|dir)\s*[:=]?\s*(forward|reverse)\b")
_STREAMS_RE = re.compile(r"(?i)\bIPERF3\b.*\b(?:streams?|parallel)\s*[:=]?\s*(\d+)\b")


def find_results(text: str) -> list[tuple[str, float]]:
    results = []
    for m in _BW_RE.finditer(text):
        results.append((m.group(2).lower(), float(m.group(1))))
    return results


def report(text: str, source: str) -> int:
    results = find_results(text)
    directions = {m.group(2).lower() for m in _DIR_RE.finditer(text)}
    streams = [int(m.group(1)) for m in _STREAMS_RE.finditer(text)]
    plausible = [r for r in results if r[1] > 0]
    if not plausible:
        print(f"FAIL: no plausible IPERF3 bandwidth result in {source}" +
              (f" (found {results})" if results else ""))
        return 1
    if any(1 > s or s > 8 for s in streams):
        print(f"FAIL: IPERF3 stream count out of range 1..8 in {source} "
              f"(found {streams})")
        return 1
    units = sorted({u for u, _ in plausible})
    print(f"PASS: {len(plausible)} IPERF3 result(s) from {source} "
          f"(units={units}, directions={sorted(directions) or ['unspecified']}, "
          f"streams={sorted(set(streams)) or ['unspecified']}, "
          f"max={max(v for _, v in plausible):.2f})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="iperf3 client result check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check IPERF3 bandwidth results from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(text, args.file)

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
        return report("".join(chunks), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
