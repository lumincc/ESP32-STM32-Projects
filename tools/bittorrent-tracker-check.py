#!/usr/bin/env python3
"""Check BitTorrent tracker announce handling from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `TRACKER` lines reporting an announce (port 6969) with a
20-byte info_hash (hex) and a peer count, and dashboard reports on
port 80; PASS when at least one plausible announce and at least one
peer report are seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_ANNOUNCE_RE = re.compile(
    r"(?i)\bTRACKER\b.*\bannounce\b[^\n]*?\binfo_hash\s*[:=]?\s*"
    r"([0-9a-fA-F]{40})")
_PORT_RE = re.compile(r"(?i)\bTRACKER\b.*\bport\s*[:=]?\s*(\d+)")
_PEERS_RE = re.compile(r"(?i)\bTRACKER\b.*\bpeers?\s*[:=]?\s*(\d+)")


def find_reports(text: str) -> tuple[list[str], list[int], list[int]]:
    hashes = [m.group(1).lower() for m in _ANNOUNCE_RE.finditer(text)]
    ports = [int(m.group(1)) for m in _PORT_RE.finditer(text)]
    peers = [int(m.group(1)) for m in _PEERS_RE.finditer(text)]
    return hashes, ports, peers


def report(hashes: list[str], ports: list[int], peers: list[int], source: str) -> int:
    if not hashes:
        print(f"FAIL: no TRACKER announce with 20-byte info_hash in {source}")
        return 1
    if not peers:
        print(f"FAIL: no TRACKER peer report in {source}")
        return 1
    if any(p not in (6969, 80) for p in ports):
        print(f"FAIL: unexpected TRACKER port(s) in {source} "
              f"(found {ports}, want 6969 or 80)")
        return 1
    print(f"PASS: {len(hashes)} announce(s), {len(peers)} peer report(s) "
          f"(max peers={max(peers)}) from {source}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="BitTorrent tracker announce check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check TRACKER announces (port 6969) and peers from {target}. No port was opened.")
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
