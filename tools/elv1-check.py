#!/usr/bin/env python3
"""Check ELV1 smart-meter telegram reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `ELV1` / `TELEGRAM` lines reporting an OBIS code (4..6
dot-separated groups of 1..3 digits, optionally with a unit suffix
such as (kWh)), a non-empty value, and a checksum marker reading
ok/pass/valid; PASS when at least one plausible report is seen.
Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_OBIS_RE = re.compile(r"^(?:\d{1,3}\.){3,5}\d{1,3}\s*(?:\([^)]+\))?$")
_OBIS_LABELED_RE = re.compile(
    r"(?i)\bobis\b\s*[:=]?\s*([^\s,;]+(?:\s*\([^)]+\))?)")
_VALUE_RE = re.compile(r"(?i)\bvalue\b\s*[:=]?\s*([^\s,;]+)")
_CHECKSUM_RE = re.compile(
    r"(?i)\b(?:checksum|crc)\b\s*[:=]?\s*(ok|fail|pass|valid|invalid)\b")
_CHECKSUM_TOKEN_RE = re.compile(
    r"(?i)^(?:checksum|crc)[:=](ok|fail|pass|valid|invalid)$")
_DEV_RE = re.compile(r"(?i)\b(?:ELV1|TELEGRAM)\b")
_OK_MARKERS = {"ok", "pass", "valid"}
_MARKERS = {"ok", "fail", "pass", "valid", "invalid"}


def _plausible(obis: str, value: str, checksum_ok: bool) -> bool:
    return (bool(_OBIS_RE.fullmatch(obis.strip()))
            and bool(value.strip()) and checksum_ok)


def find_reports(text: str) -> list[tuple[str, str, bool]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device digits such as
        # the 1 in ELV1 are not read as data.
        rest = line[dev_m.end():]
        obis_m = _OBIS_LABELED_RE.search(rest)
        value_m = _VALUE_RE.search(rest)
        checksum_m = _CHECKSUM_RE.search(rest)
        if obis_m and value_m and checksum_m:
            values = (obis_m.group(1).strip(), value_m.group(1).strip(),
                      checksum_m.group(1).lower() in _OK_MARKERS)
            if _plausible(*values):
                reports.append(values)
            continue
        # Positional form only: `ELV1 <OBIS> <value> checksum ok`.
        tokens = [tok.strip(",;") for tok in rest.split()]
        if len(tokens) < 3:
            continue
        obis = tokens[0]
        idx = 1
        if re.fullmatch(r"\([^)]+\)", tokens[1]):
            obis = f"{obis}{tokens[1]}"
            idx = 2
            if len(tokens) < 4:
                continue
        value = tokens[idx]
        if not value or value.lower() in _MARKERS | {"checksum", "crc"}:
            continue
        idx += 1
        marker = None
        if idx < len(tokens) and tokens[idx].lower() in {"checksum", "crc"}:
            if idx + 1 < len(tokens):
                marker = tokens[idx + 1].lower()
        elif idx < len(tokens):
            glued_m = _CHECKSUM_TOKEN_RE.match(tokens[idx])
            if glued_m:
                marker = glued_m.group(1).lower()
            elif tokens[idx].lower() in _MARKERS:
                marker = tokens[idx].lower()
        if marker not in _MARKERS:
            continue
        values = (obis, value, marker in _OK_MARKERS)
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[str, str, bool]], source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible ELV1 report (OBIS 4..6 dot-separated "
              f"groups, value, checksum ok/pass/valid) in {source}")
        return 1
    obises = sorted({r[0] for r in reports})
    values = [r[1] for r in reports]
    print(f"PASS: {len(reports)} ELV1 report(s) from {source} "
          f"(OBIS: {', '.join(obises)}, values: {', '.join(values)}, "
          f"checksum ok)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="ELV1 smart-meter telegram check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check ELV1 telegram reports (OBIS 4..6 "
              f"dot-separated groups, value, checksum ok/pass/valid) from "
              f"{target}. No port was opened.")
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
