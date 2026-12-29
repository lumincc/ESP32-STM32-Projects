#!/usr/bin/env python3
"""Check USB print server TCP 9100 RAW forwarding from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `USB-PRINT` lines reporting a detected USB Printer class
device and TCP 9100 sessions forwarding bulk OUT bytes; PASS when
at least one printer device and at least one forwarded byte count
(> 0) are seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEVICE_RE = re.compile(
    r"(?i)\bUSB-PRINT\b.*\b(?:device|printer|class)\b[^\n]*?"
    r"\b(?:printer|class\s*07|bulk)\b")
_FORWARD_RE = re.compile(
    r"(?i)\bUSB-PRINT\b.*\b(?:forward|session|bulk)\b[^\n]*?"
    r"\b(?:bytes|byte)\s*[:=]?\s*(\d+)")
_PORT_RE = re.compile(r"(?i)\bUSB-PRINT\b.*\bport\s*[:=]?\s*(\d+)")


def find_reports(text: str) -> tuple[int, list[int], list[int]]:
    devices = len(_DEVICE_RE.findall(text))
    forwarded = [int(m.group(1)) for m in _FORWARD_RE.finditer(text)]
    ports = [int(m.group(1)) for m in _PORT_RE.finditer(text)]
    return devices, forwarded, ports


def report(devices: int, forwarded: list[int], ports: list[int], source: str) -> int:
    if devices == 0:
        print(f"FAIL: no USB Printer class device in {source}")
        return 1
    if not any(b > 0 for b in forwarded):
        print(f"FAIL: no forwarded bytes (> 0) in {source}" +
              (f" (found {forwarded})" if forwarded else ""))
        return 1
    if ports and any(p != 9100 for p in ports):
        print(f"FAIL: unexpected TCP port(s) in {source} (found {ports}, want 9100)")
        return 1
    print(f"PASS: {devices} USB Printer device(s), {len(forwarded)} "
          f"forward report(s) ({sum(forwarded)} byte(s) total) from {source}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="USB print server TCP 9100 check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check USB-PRINT device detection and TCP 9100 forwarding from {target}. No port was opened.")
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
