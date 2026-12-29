#!/usr/bin/env python3
"""Check ESP32 motor-monitor vibration reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `MOTOR-MONITOR` / `MOTOR` / `FFT` lines reporting RPM from
the TCRT5000 blade tachometer (0..6000), the once-per-rev vibration
component from the ADXL345 SPI tri-axis accelerometer and onboard FFT
(0..100), a healthy baseline (0..100), and a health verdict comparing
the once-per-rev component against that baseline; PASS when at least
one plausible report carrying a health verdict is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_RPM_RE = re.compile(r"(?i)\brpm\b\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_ONCE_RE = re.compile(
    r"(?i)\b(?:1x|once[_-]?per[_-]?rev|vibration)\b\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_BASE_RE = re.compile(r"(?i)\bbaseline\b\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_VERDICT_RE = re.compile(
    r"(?i)\b(?:health|verdict|status)\b\s*[:=]\s*"
    r"(ok|healthy|normal|imbalance|unbalanced|warn|alarm|warning|imbalanced)\b")
_VERDICT_WORD_RE = re.compile(
    r"(?i)\b(ok|healthy|normal|imbalance|unbalanced|warn|alarm|warning|imbalanced)\b")
_DEV_RE = re.compile(r"(?i)\b(?:MOTOR-MONITOR|MOTOR|FFT)\b")
_SENSOR_RE = re.compile(r"(?i)\b(?:ADXL345|TCRT5000)\b")


def _plausible(rpm: float, once_per_rev: float, baseline: float) -> bool:
    return 0 <= rpm <= 6000 and 0 <= once_per_rev <= 100 and 0 <= baseline <= 100


def find_reports(text: str) -> list[tuple[float, float, float, str]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so sensor digits such as the
        # 345 in ADXL345 are not read as data.
        rest = _SENSOR_RE.sub(" ", line[dev_m.end():])
        rpm_m = _RPM_RE.search(rest)
        once_m = _ONCE_RE.search(rest)
        base_m = _BASE_RE.search(rest)
        verdict_m = _VERDICT_RE.search(rest)
        if rpm_m and once_m and base_m and verdict_m:
            values = (float(rpm_m.group(1)), float(once_m.group(1)),
                      float(base_m.group(1)))
            if _plausible(*values):
                reports.append((*values, verdict_m.group(1).lower()))
            continue
        # Positional form only: standalone numeric tokens. This keeps
        # label digits such as the 1 in 1x=2.1 out of the values.
        nums = [tok.strip(",;") for tok in rest.split()
                if re.fullmatch(r"-?\d+(?:\.\d+)?", tok.strip(",;"))]
        verdict_word = _VERDICT_WORD_RE.search(rest)
        if len(nums) < 3 or not verdict_word:
            continue
        values = (float(nums[0]), float(nums[1]), float(nums[2]))
        if _plausible(*values):
            reports.append((*values, verdict_word.group(1).lower()))
    return reports


def report(reports: list[tuple[float, float, float, str]], source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible motor-monitor report (RPM 0..6000, "
              f"once-per-rev 0..100, baseline 0..100, health verdict) in {source}")
        return 1
    rpms = [r[0] for r in reports]
    onces = [r[1] for r in reports]
    bases = [r[2] for r in reports]
    verdicts = sorted({r[3] for r in reports})
    print(f"PASS: {len(reports)} motor-monitor report(s) from {source} "
          f"(RPM: {min(rpms):.1f}..{max(rpms):.1f}, "
          f"once-per-rev: {min(onces):.3f}..{max(onces):.3f}, "
          f"baseline: {min(bases):.3f}..{max(bases):.3f}, "
          f"verdicts: {', '.join(verdicts)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Motor-monitor vibration check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check motor-monitor vibration reports (RPM 0..6000, "
              f"once-per-rev vibration 0..100, baseline 0..100, health verdict) from {target}. No port was opened.")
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
