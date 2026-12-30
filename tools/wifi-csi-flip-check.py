#!/usr/bin/env python3
"""Check ESP32 Wi-Fi CSI signal-flip diagnostic reports from serial.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `WIFI-CSI-FLIP` / `CSI-FLIP` / `WIFI-CSI` lines reporting a
sample count, a flip rate (0..1), and a collection window in seconds
(0..3600), covering the CSI callback, joining a 2.4 GHz network,
pinging the gateway, and collecting samples for a fixed window over
serial output. Labeled forms use samples= / count= / n=, flip_rate=
/ flip= / rate=, and window= / window_s= / duration= / duration_s=.
The positional form is `WIFI-CSI-FLIP 128 0.42 10` (samples,
flip_rate, window_s). Plausible when samples is an integer 1..100000,
flip_rate is 0..1, and window_s is 0..3600; PASS when at least one
plausible report is seen. Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR
(bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:WIFI-CSI-FLIP|CSI-FLIP|WIFI-CSI)\b")
_SAMPLES_RE = re.compile(
    r"(?i)\b(?:samples|count|n)\b\s*[:=]\s*([^\s,;]+)")
_FLIP_RE = re.compile(
    r"(?i)\b(?:flip_rate|flip|rate)\b\s*[:=]\s*([^\s,;]+)")
_WINDOW_RE = re.compile(
    r"(?i)\b(?:window_s|window|duration_s|duration)\b\s*[:=]\s*([^\s,;]+)")
_INT_RE = re.compile(r"^-?\d+$")
_NUM_RE = re.compile(r"^-?\d+(?:\.\d+)?$")


def _plausible(samples: int, flip_rate: float, window_s: float) -> bool:
    return (
        1 <= samples <= 100000
        and 0 <= flip_rate <= 1
        and 0 <= window_s <= 3600
    )


def _parse_int(value: str) -> int | None:
    value = value.strip(",;")
    if not _INT_RE.fullmatch(value):
        return None
    return int(value)


def _parse_float(value: str) -> float | None:
    value = value.strip(",;")
    if not _NUM_RE.fullmatch(value):
        return None
    return float(value)


def find_reports(text: str) -> list[tuple[int, float, float]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device words are not
        # read as data.
        rest = line[dev_m.end():]
        samples_m = _SAMPLES_RE.search(rest)
        flip_m = _FLIP_RE.search(rest)
        window_m = _WINDOW_RE.search(rest)
        if samples_m or flip_m or window_m:
            # Labeled form: all three fields are required. A bad
            # value is never rescued by the positional form below.
            if not (samples_m and flip_m and window_m):
                continue
            samples = _parse_int(samples_m.group(1))
            flip_rate = _parse_float(flip_m.group(1))
            window_s = _parse_float(window_m.group(1))
            if samples is None or flip_rate is None or window_s is None:
                continue
            if _plausible(samples, flip_rate, window_s):
                reports.append((samples, flip_rate, window_s))
            continue
        # Positional form only: samples, flip_rate, and window_s
        # tokens, in order.
        tokens = [tok.strip(",;") for tok in rest.split()]
        if len(tokens) < 3 or "=" in tokens[0] or ":" in tokens[0]:
            continue
        if not _INT_RE.fullmatch(tokens[0]):
            continue
        if not _NUM_RE.fullmatch(tokens[1]):
            continue
        if not _NUM_RE.fullmatch(tokens[2]):
            continue
        values = (int(tokens[0]), float(tokens[1]), float(tokens[2]))
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[int, float, float]], source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible Wi-Fi CSI flip report "
              f"(samples 1..100000, flip_rate 0..1, window_s 0..3600) "
              f"in {source}")
        return 1
    samples = [r[0] for r in reports]
    flip_rates = [r[1] for r in reports]
    windows = [r[2] for r in reports]
    print(f"PASS: {len(reports)} Wi-Fi CSI flip report(s) from {source} "
          f"(samples: {min(samples)}..{max(samples)}, "
          f"flip_rate: {min(flip_rates):.3f}..{max(flip_rates):.3f}, "
          f"window_s: {min(windows):.3f}..{max(windows):.3f})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="ESP32 Wi-Fi CSI flip check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check Wi-Fi CSI flip reports "
              f"(samples 1..100000, flip_rate 0..1, window_s 0..3600) "
              f"from {target}. No port was opened.")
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
