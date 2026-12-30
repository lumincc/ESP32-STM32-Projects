#!/usr/bin/env python3
"""Check ESP32 CSI pose RX reports from serial.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `CSI-POSE-RX` / `CSI-POSE` / `POSE-RX` lines reporting a
frame size, a subcarrier count, a sample rate, and a serial baud,
covering single-board RX CSI collection: ESP-NOW beacon receive
and CSI callback, per-subcarrier amplitude extraction, and 130-byte
frame output over serial at 921600 baud (no host Python inference,
no 6-board array). Labeled forms use frame_size= / frame= / size=,
subcarriers= / subcarrier= / n_sub=, sample_rate= / rate= / hz=,
and baud= / serial_baud=. The positional form is
`CSI-POSE-RX 130 64 100 921600` (frame_size, subcarriers,
sample_rate, baud). Plausible when frame_size is exactly 130,
subcarriers is 1..256, sample_rate is 0..10000, and baud is one of
the standard rates 9600, 19200, 38400, 57600, 115200, 230400,
460800, 921600; PASS when at least one plausible report is seen.
The --baud CLI default stays 115200; 921600 is a parsed report
field. Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR
(bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:CSI-POSE-RX|CSI-POSE|POSE-RX)\b")
_FRAME_RE = re.compile(
    r"(?i)\b(?:frame_size|frame|size)\b\s*[:=]\s*([^\s,;]+)")
_SUB_RE = re.compile(
    r"(?i)\b(?:subcarriers|subcarrier|n_sub)\b\s*[:=]\s*([^\s,;]+)")
_RATE_RE = re.compile(
    r"(?i)\b(?:sample_rate|rate|hz)\b\s*[:=]\s*([^\s,;]+)")
_BAUD_RE = re.compile(
    r"(?i)\b(?:serial_baud|baud)\b\s*[:=]\s*([^\s,;]+)")
_INT_RE = re.compile(r"^-?\d+$")
_NUM_RE = re.compile(r"^-?\d+(?:\.\d+)?$")
_BAUD_OK = {9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600}


def _plausible(frame_size: int, subcarriers: int, sample_rate: float, baud: int) -> bool:
    return (
        frame_size == 130
        and 1 <= subcarriers <= 256
        and 0 <= sample_rate <= 10000
        and baud in _BAUD_OK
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


def find_reports(text: str) -> list[tuple[int, int, float, int]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device words are not
        # read as data.
        rest = line[dev_m.end():]
        frame_m = _FRAME_RE.search(rest)
        sub_m = _SUB_RE.search(rest)
        rate_m = _RATE_RE.search(rest)
        baud_m = _BAUD_RE.search(rest)
        if frame_m or sub_m or rate_m or baud_m:
            # Labeled form: all four fields are required. A bad
            # value is never rescued by the positional form below.
            if not (frame_m and sub_m and rate_m and baud_m):
                continue
            frame_size = _parse_int(frame_m.group(1))
            subcarriers = _parse_int(sub_m.group(1))
            sample_rate = _parse_float(rate_m.group(1))
            baud = _parse_int(baud_m.group(1))
            if (
                frame_size is None
                or subcarriers is None
                or sample_rate is None
                or baud is None
            ):
                continue
            if _plausible(frame_size, subcarriers, sample_rate, baud):
                reports.append((frame_size, subcarriers, sample_rate, baud))
            continue
        # Positional form only: frame_size, subcarriers,
        # sample_rate, and baud tokens, in order.
        tokens = [tok.strip(",;") for tok in rest.split()]
        if len(tokens) < 4 or "=" in tokens[0] or ":" in tokens[0]:
            continue
        if not _INT_RE.fullmatch(tokens[0]):
            continue
        if not _INT_RE.fullmatch(tokens[1]):
            continue
        if not _NUM_RE.fullmatch(tokens[2]):
            continue
        if not _INT_RE.fullmatch(tokens[3]):
            continue
        values = (int(tokens[0]), int(tokens[1]), float(tokens[2]), int(tokens[3]))
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[int, int, float, int]], source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible CSI pose RX report "
              f"(frame_size 130, subcarriers 1..256, "
              f"sample_rate 0..10000, baud 9600, 19200, 38400, "
              f"57600, 115200, 230400, 460800, 921600) in {source}")
        return 1
    frame_sizes = [r[0] for r in reports]
    subcarriers = [r[1] for r in reports]
    sample_rates = [r[2] for r in reports]
    bauds = [r[3] for r in reports]
    print(f"PASS: {len(reports)} CSI pose RX report(s) from {source} "
          f"(frame_size: {min(frame_sizes)}..{max(frame_sizes)}, "
          f"subcarriers: {min(subcarriers)}..{max(subcarriers)}, "
          f"sample_rate: {min(sample_rates):.3f}..{max(sample_rates):.3f}, "
          f"baud: {min(bauds)}..{max(bauds)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="ESP32 CSI pose RX check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check CSI pose RX reports "
              f"(frame_size 130, subcarriers 1..256, "
              f"sample_rate 0..10000, baud 9600, 19200, 38400, "
              f"57600, 115200, 230400, 460800, 921600) "
              f"from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except (OSError, UnicodeDecodeError) as exc:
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
    except (serial.SerialException, ValueError) as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
