#!/usr/bin/env python3
"""Check STM32F429 MNIST inference reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `MNIST` / `F429-MNIST` / `INFERENCE` lines reporting a
digit (integer 0..9), a confidence (0..1), and optionally the
inference latency in milliseconds (latency_ms, 0..10000); PASS
when at least one plausible report is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DIGIT_RE = re.compile(r"(?i)\bdigit\b\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_CONF_RE = re.compile(r"(?i)\b(?:confidence|conf)\b\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_LATENCY_RE = re.compile(
    r"(?i)\b(?:latency_ms|latency|inference_ms)\b\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_DEV_RE = re.compile(r"(?i)\b(?:F429-MNIST|MNIST|INFERENCE)\b")


def _plausible(digit: int, confidence: float,
               latency_ms: float | None) -> bool:
    if not (0 <= digit <= 9 and 0 <= confidence <= 1):
        return False
    return latency_ms is None or 0 <= latency_ms <= 10000


def find_reports(text: str) -> list[tuple[int, float, float | None]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device digits such as
        # the 429 in F429-MNIST are not read as data.
        rest = line[dev_m.end():]
        digit_m = _DIGIT_RE.search(rest)
        conf_m = _CONF_RE.search(rest)
        latency_m = _LATENCY_RE.search(rest)
        if digit_m and conf_m:
            # A decimal digit token such as 3.0 is not an integer digit.
            if "." in digit_m.group(1):
                continue
            values = (int(digit_m.group(1)), float(conf_m.group(1)),
                      float(latency_m.group(1)) if latency_m else None)
            if _plausible(*values):
                reports.append(values)
            continue
        # Positional form only: standalone numeric tokens. This keeps
        # glued values such as digit=3 out of the values. Latency is
        # optional; digit and confidence are required.
        nums = [tok.strip(",;") for tok in rest.split()
                if re.fullmatch(r"-?\d+(?:\.\d+)?", tok.strip(",;"))]
        if len(nums) < 2 or "." in nums[0]:
            continue
        values = (int(nums[0]), float(nums[1]),
                  float(nums[2]) if len(nums) >= 3 else None)
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[int, float, float | None]],
           source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible MNIST report (digit 0..9, "
              f"confidence 0..1, latency_ms 0..10000) in {source}")
        return 1
    digits = sorted({r[0] for r in reports})
    confidences = [r[1] for r in reports]
    latencies = [r[2] for r in reports if r[2] is not None]
    summary = (f"PASS: {len(reports)} MNIST report(s) from {source} "
               f"(digits: {', '.join(str(d) for d in digits)}, "
               f"confidence: {min(confidences):.3f}..{max(confidences):.3f}")
    if latencies:
        summary += f", latency_ms: {min(latencies):.3f}..{max(latencies):.3f}"
    print(summary + ")")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="STM32F429 MNIST inference check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check MNIST inference reports (digit 0..9, "
              f"confidence 0..1, latency_ms 0..10000) from {target}. No port was opened.")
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
