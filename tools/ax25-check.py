#!/usr/bin/env python3
"""Check AX.25 / APRS packet reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `AX25` lines reporting a source callsign and a destination
callsign (1..6 uppercase alphanumerics, optional -SSID 0..15) and a
non-empty information field; PASS when at least one plausible report
is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

# Trailing lookahead rejects over-long bases and SSIDs with 3+ digits.
_CALL = r"(?<![A-Za-z0-9-])([A-Z0-9]{1,6})(?:-([0-9]{1,2}))?(?![-A-Za-z0-9])"
_CALL_RE = re.compile(_CALL)
_SRC_RE = re.compile(r"\b(?i:src|source|from|caller)\s*[:=]\s*" + _CALL)
_DST_RE = re.compile(r"\b(?i:dst|dest|destination|to|target)\s*[:=]\s*" + _CALL)
_INFO_RE = re.compile(r"\b(?i:info|information|payload|data|message)\s*[:=]\s*(\S.*)?")
_DEV_RE = re.compile(r"(?i)\bAX25\b")


def _callsign(m: re.Match[str]) -> str | None:
    base, ssid = m.group(1), m.group(2)
    if ssid is not None and not 0 <= int(ssid) <= 15:
        return None
    return f"{base}-{int(ssid)}" if ssid is not None else base


def find_reports(text: str) -> list[tuple[str, str, bool]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        rest = line[dev_m.end():]
        src_m = _SRC_RE.search(rest)
        dst_m = _DST_RE.search(rest)
        if src_m and dst_m:
            src = _callsign(src_m)
            dst = _callsign(dst_m)
            info_m = _INFO_RE.search(rest)
            if (src and dst and info_m and info_m.group(1)
                    and info_m.group(1).strip()):
                reports.append((src, dst, True))
            continue
        calls = list(_CALL_RE.finditer(rest))
        if len(calls) < 2:
            continue
        src = _callsign(calls[0])
        dst = _callsign(calls[1])
        if not src or not dst:
            continue
        info_m = _INFO_RE.search(rest)
        if info_m:
            if info_m.group(1) and info_m.group(1).strip():
                reports.append((src, dst, True))
            continue
        if re.sub(r"^[\s:>]+", "", rest[calls[1].end():].strip()):
            reports.append((src, dst, True))
    return reports


def report(reports: list[tuple[str, str, bool]], source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible AX25 report (valid src/dst callsigns and info field) in {source}")
        return 1
    srcs = sorted({r[0] for r in reports})
    dsts = sorted({r[1] for r in reports})
    print(f"PASS: {len(reports)} AX25 report(s) from {source} "
          f"(src: {', '.join(srcs)}, dst: {', '.join(dsts)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="AX.25 / APRS packet report check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check AX25 packet reports (src/dst callsigns and information field) from {target}. No port was opened.")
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
