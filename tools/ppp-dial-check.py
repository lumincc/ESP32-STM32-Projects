#!/usr/bin/env python3
"""Check PPP dial-up via AT init from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `PPP` lines reporting a state (init, dialing, connected,
disconnected, error) and, for connected, an IPv4 address (dotted
quad, each octet 0..255); PASS when at least one connected report
with a valid IPv4 address is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_STATES = {"init", "dialing", "connected", "disconnected", "error"}
_STATE_RE = re.compile(r"(?i)\bstate\s*[:=]?\s*([A-Za-z]+)")
_STATE_WORD_RE = re.compile(r"(?i)\b(init|dialing|connected|disconnected|error)\b")
_IP_RE = re.compile(r"(?i)\bip(?:_addr|_address|v4|address)?\s*[:=]?\s*(\d{1,3}(?:\.\d{1,3}){3})")
_BARE_IP_RE = re.compile(r"\b(\d{1,3}(?:\.\d{1,3}){3})\b")


def _valid_ip(value: str) -> bool:
    return all(0 <= int(octet) <= 255 for octet in value.split("."))


def find_reports(text: str) -> list[tuple[str, str | None]]:
    reports = []
    for line in text.splitlines():
        if not re.search(r"(?i)\bPPP\b", line):
            continue
        state_m = _STATE_RE.search(line)
        if state_m:
            state = state_m.group(1).lower()
        else:
            word_m = _STATE_WORD_RE.search(line)
            state = word_m.group(1).lower() if word_m else None
        if state not in _STATES:
            continue
        ip_m = _IP_RE.search(line) or _BARE_IP_RE.search(line)
        ip = ip_m.group(1) if ip_m and _valid_ip(ip_m.group(1)) else None
        reports.append((state, ip))
    return reports


def report(reports: list[tuple[str, str | None]], source: str) -> int:
    connected = [ip for state, ip in reports if state == "connected" and ip]
    if not connected:
        print(f"FAIL: no PPP connected report with valid IPv4 address in {source}")
        return 1
    print(f"PASS: {len(connected)} connected report(s) from {source} "
          f"(unique IPs: {len(set(connected))})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="PPP dial-up check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check PPP dial-up states from {target}. No port was opened.")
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
