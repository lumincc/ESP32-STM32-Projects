#!/usr/bin/env python3
"""Send test bytes on a serial port and report whether the board echoed them.

Exit codes: 0 = PASS (echo received), 1 = FAIL (no echo within timeout),
2 = ERROR (port cannot be opened / bad arguments / pyserial missing).
Operator-only: this opens a real serial port. Use --dry-run to preview.
"""

import argparse
import sys
import time


def main() -> int:
    parser = argparse.ArgumentParser(description="Serial echo check via pyserial.")
    parser.add_argument("--port", required=True, help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--payload", default="ping", help="Bytes to send; must be echoed back")
    parser.add_argument("--timeout", type=float, default=2.0, help="Seconds to wait for echo")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open the port")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would open {args.port} at {args.baud} baud, send {args.payload!r}, "
              f"wait up to {args.timeout}s for echo. No port was opened.")
        return 0

    try:
        import serial
    except ModuleNotFoundError:
        print("ERROR: pyserial is not installed", file=sys.stderr)
        return 2

    try:
        with serial.Serial(args.port, args.baud, timeout=args.timeout) as ser:
            ser.reset_input_buffer()
            ser.write(args.payload.encode())
            ser.flush()
            deadline = time.time() + args.timeout
            received = bytearray()
            while time.time() < deadline:
                chunk = ser.read(64)
                if chunk:
                    received += chunk
                    if args.payload.encode() in bytes(received):
                        print(f"PASS: echo received on {args.port}: {bytes(received)!r}")
                        return 0
            print(f"FAIL: no echo of {args.payload!r} within {args.timeout}s on {args.port} "
                  f"(received {bytes(received)!r})")
            return 1
    except serial.SerialException as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
