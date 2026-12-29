#!/usr/bin/env python3
"""Check MAX31856 thermocouple readings from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `MAX31856` lines reporting a thermocouple (hot junction)
temperature in C (-200..1300), an optional cold-junction temperature
in C (-55..125), and fault flags (open circuit / short / fault); PASS
when at least one reading with a plausible hot-junction temperature
and no fault flag is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_HOT_RE = re.compile(
    r"(?i)\b(?:hot(?:[_-]junction)?|thermocouple|tc|temp(?:erature)?|junction)"
    r"(?:_c)?\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_COLD_RE = re.compile(
    r"(?i)\b(?:cold(?:[_-]junction)?|cj|ambient|internal)(?:_c)?"
    r"\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_NUM_RE = re.compile(r"-?\d+(?:\.\d+)?")
_FAULT_VAL_RE = re.compile(r"(?i)\bfault\s*[:=]\s*(\S+)")
_FAULT_WORD_RE = re.compile(
    r"(?i)\b(?:open(?:[_-]circuit)?|short(?:[_-]?(?:circuit|gnd|vcc|ground|supply))?|shorted|fault)\b")
_FAULT_CLEAR = {"false", "0", "no", "none", "ok", "clear", "0x0", "0x0000"}


def _is_fault(line: str) -> bool:
    m = _FAULT_VAL_RE.search(line)
    if m:
        token = m.group(1).lower().rstrip(".,;")
        if token in _FAULT_CLEAR:
            return False
        try:
            return int(token, 0) != 0
        except ValueError:
            return True
    return bool(_FAULT_WORD_RE.search(line))


def find_reports(text: str) -> list[tuple[float, float | None, bool]]:
    reports = []
    for line in text.splitlines():
        if not re.search(r"(?i)\bMAX31856\b", line):
            continue
        hot_m = _HOT_RE.search(line)
        cold_m = _COLD_RE.search(line)
        if hot_m:
            hot = float(hot_m.group(1))
            cold = float(cold_m.group(1)) if cold_m else None
        else:
            # Scan after the device token so its digits are not read as a temperature.
            nums = _NUM_RE.findall(line[re.search(r"(?i)\bMAX31856\b", line).end():])
            if not nums:
                continue
            hot = float(nums[0])
            cold = float(nums[1]) if len(nums) > 1 else None
        reports.append((hot, cold, _is_fault(line)))
    return reports


def report(reports: list[tuple[float, float | None, bool]], source: str) -> int:
    good = [r for r in reports if -200 <= r[0] <= 1300 and not r[2]
            and (r[1] is None or -55 <= r[1] <= 125)]
    if not good:
        print(f"FAIL: no plausible MAX31856 reading with no fault in {source}")
        return 1
    hots = [r[0] for r in good]
    colds = [r[1] for r in good if r[1] is not None]
    detail = f"hot: {min(hots):.1f}..{max(hots):.1f} C"
    if colds:
        detail += f", cold: {min(colds):.1f}..{max(colds):.1f} C"
    print(f"PASS: {len(good)} MAX31856 reading(s) from {source} ({detail})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="MAX31856 thermocouple check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check MAX31856 thermocouple readings from {target}. No port was opened.")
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
