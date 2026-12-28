#!/usr/bin/env python3
"""I2S self-test via serial log (DOUT shorted to DIN, 10s window).

Default is dry-run: prints the expected self-test shape and exits.
--file parses an offline serial log for `I2S ... PASS/FAIL` lines
and reports the last result. Real serial collection is via --port.
Exit codes: 0 = PASS (self-test passed), 1 = FAIL (no PASS found),
2 = ERROR (bad args / port or file cannot be opened).
"""

import argparse
import re
import sys
import time


def find_result(text: str) -> str | None:
    matches = re.findall(r"(?i)\bI2S\b[^\n]*\b(PASS|FAIL)\b", text)
    return matches[-1].upper() if matches else None


def report(result: str | None, source: str) -> int:
    if result == "PASS":
        print(f"PASS: I2S self-test passed in {source}")
        return 0
    print(f"FAIL: no I2S PASS in {source}" + (f" (last result: {result})" if result else ""))
    return 1


def main() -> int:
    parser = argparse.ArgumentParser(description="I2S self-test result check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print expected shape; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would check I2S self-test (DOUT shorted to DIN, {args.duration}s window) "
              f"for an `I2S ... PASS` line. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except OSError as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_result(text), args.file)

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
        return report(find_result("".join(chunks)), args.port)
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
