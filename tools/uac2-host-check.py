#!/usr/bin/env python3
"""Check ESP32 UAC2 host reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `UAC2-HOST` / `UAC2` / `USB-AUDIO` lines reporting a USB
device path (e.g. 1-1 or 2-3.4), a UAC2 descriptor status, and a
stream state, covering USB host enumeration, UAC2 descriptor
parsing and clock-topology traversal, and stream start/stop.
Labeled forms use device= / dev=, descriptor= / desc=, and
stream= / state=. The positional form is
`UAC2-HOST 1-1.2 ok running` (device, descriptor, stream).
Plausible when the device is a USB path, the descriptor reads
ok/parsed/valid, and the stream state is idle/running/stopped;
PASS when at least one plausible report is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:UAC2-HOST|UAC2|USB-AUDIO)\b")
_DEVICE_RE = re.compile(r"(?i)\b(?:device|dev)\b\s*[:=]\s*([^\s,;]+)")
_DESCRIPTOR_RE = re.compile(
    r"(?i)\b(?:descriptor|desc)\b\s*[:=]\s*([^\s,;]+)")
_STREAM_RE = re.compile(r"(?i)\b(?:stream|state)\b\s*[:=]\s*([^\s,;]+)")
_DEVICE_SHAPE_RE = re.compile(r"^\d+(?:[-.]\d+)+$")
_DESCRIPTOR_OK = {"ok", "parsed", "valid"}
_STREAM_OK = {"idle", "running", "stopped"}


def _plausible(device: str, descriptor: str, stream: str) -> bool:
    return (
        _DEVICE_SHAPE_RE.fullmatch(device) is not None
        and descriptor.lower() in _DESCRIPTOR_OK
        and stream.lower() in _STREAM_OK
    )


def find_reports(text: str) -> list[tuple[str, str, str]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device words are not
        # read as data.
        rest = line[dev_m.end():]
        device_m = _DEVICE_RE.search(rest)
        descriptor_m = _DESCRIPTOR_RE.search(rest)
        stream_m = _STREAM_RE.search(rest)
        if device_m or descriptor_m or stream_m:
            # Labeled form: all three fields are required. A bad
            # value is never rescued by the positional form below.
            if not (device_m and descriptor_m and stream_m):
                continue
            values = (
                device_m.group(1).strip(",;"),
                descriptor_m.group(1).strip(",;").lower(),
                stream_m.group(1).strip(",;").lower(),
            )
            if _plausible(*values):
                reports.append(values)
            continue
        # Positional form only: device, descriptor, and stream
        # tokens, in order.
        tokens = [tok.strip(",;") for tok in rest.split()]
        if len(tokens) < 3 or "=" in tokens[0] or ":" in tokens[0]:
            continue
        values = (tokens[0], tokens[1].lower(), tokens[2].lower())
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[str, str, str]], source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible UAC2 host report "
              f"(USB device path, descriptor ok/parsed/valid, "
              f"stream idle/running/stopped) in {source}")
        return 1
    devices = sorted({r[0] for r in reports})
    descriptors = sorted({r[1] for r in reports})
    streams = sorted({r[2] for r in reports})
    print(f"PASS: {len(reports)} UAC2 host report(s) from {source} "
          f"(devices: {', '.join(devices)}, "
          f"descriptor: {', '.join(descriptors)}, "
          f"stream: {', '.join(streams)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="ESP32 UAC2 host check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check UAC2 host reports "
              f"(USB device path, descriptor ok/parsed/valid, "
              f"stream idle/running/stopped) from {target}. "
              f"No port was opened.")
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
