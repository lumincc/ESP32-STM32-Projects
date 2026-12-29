#!/usr/bin/env python3
"""Check USB HID gamepad reports and servo mapping from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `GAMEPAD` lines reporting axis values (-32768..32767) or
button states, and `SERVO` lines reporting a channel and angle
(0..180 deg, e.g. LEDC 50 Hz mapping); PASS when at least one
gamepad report and at least one plausible servo angle are seen.
Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time


def find_reports(text: str) -> tuple[int, int]:
    axes = re.findall(r"(?i)\bGAMEPAD\b.*\baxis\s*[:=]?\s*\w+\s+(-?\d+)", text)
    buttons = re.findall(
        r"(?i)\bGAMEPAD\b.*\bbutton\s*[:=]?\s*\d+\s*[:=]?\s*"
        r"(?:0|1|ON|OFF|PRESSED|RELEASED|DOWN|UP)\b", text)
    plausible_axes = sum(1 for v in axes if -32768 <= int(v) <= 32767)
    return plausible_axes, len(buttons)


def find_servos(text: str) -> list[tuple[int, float]]:
    servos = []
    for m in re.finditer(
            r"(?i)\bSERVO\b.*\b(?:ch|channel)\s*[:=]?\s*(\d+)\b"
            r"[^\n]*?\bangle\s*[:=]?\s*(\d+(?:\.\d+)?)", text):
        servos.append((int(m.group(1)), float(m.group(2))))
    return servos


def report(text: str, source: str) -> int:
    axes, buttons = find_reports(text)
    servos = find_servos(text)
    plausible = [(ch, a) for ch, a in servos if 0 <= a <= 180]
    if axes + buttons == 0:
        print(f"FAIL: no GAMEPAD axis/button report in {source}")
        return 1
    if not plausible:
        print(f"FAIL: no plausible SERVO angle (0..180 deg) in {source}" +
              (f" (found {servos})" if servos else ""))
        return 1
    print(f"PASS: {axes} gamepad axis report(s), {buttons} button event(s), "
          f"{len(plausible)} servo angle(s) from {source} "
          f"(channels {sorted({ch for ch, _ in plausible})})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="USB HID gamepad + servo mapping check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check GAMEPAD reports and SERVO angles (0..180 deg) from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(text, args.file)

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
        return report("".join(chunks), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
