#!/usr/bin/env python3
"""Check ESP32 NetLink-core reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `NETLINK` / `SATURN-MODEM` lines reporting a frame validity,
a dial/answer state, and a PPP negotiation stage, covering Sega
Saturn NetLink frame parsing, the dial/answer state machine, and the
PPP negotiation skeleton over serial input (no USB modem or
phone-line hardware).
Labeled forms use frame= / validity= / frame_valid=, state=, and
ppp= / negotiation=. The positional form is
`NETLINK ok dialing negotiating` (frame, state, ppp).
Plausible when the frame marker reads ok/valid, the state is
idle/dialing/answering/connected/disconnected, and the PPP stage is
idle/negotiating/established/failed; PASS when at least one plausible
report is seen and at least one report reaches a connected state
with an established PPP stage. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:NETLINK|SATURN-MODEM)\b")
_FRAME_RE = re.compile(
    r"(?i)\b(?:frame_valid|frame|validity)\b\s*[:=]\s*([^\s,;]+)")
_STATE_RE = re.compile(r"(?i)\bstate\b\s*[:=]\s*([^\s,;]+)")
_PPP_RE = re.compile(
    r"(?i)\b(?:ppp|negotiation)\b\s*[:=]\s*([^\s,;]+)")
_FRAME_OK = {"ok", "valid"}
_STATE_OK = {"idle", "dialing", "answering", "connected", "disconnected"}
_PPP_OK = {"idle", "negotiating", "established", "failed"}


def _plausible(frame: str, state: str, ppp: str) -> bool:
    return (
        frame.lower() in _FRAME_OK
        and state.lower() in _STATE_OK
        and ppp.lower() in _PPP_OK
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
        frame_m = _FRAME_RE.search(rest)
        state_m = _STATE_RE.search(rest)
        ppp_m = _PPP_RE.search(rest)
        if frame_m or state_m or ppp_m:
            # Labeled form: all three fields are required. A bad
            # value is never rescued by the positional form below.
            if not (frame_m and state_m and ppp_m):
                continue
            values = (
                frame_m.group(1).strip(",;").lower(),
                state_m.group(1).strip(",;").lower(),
                ppp_m.group(1).strip(",;").lower(),
            )
            if _plausible(*values):
                reports.append(values)
            continue
        # Positional form only: frame, state, and ppp tokens, in
        # order.
        tokens = [tok.strip(",;") for tok in rest.split()]
        if len(tokens) < 3 or "=" in tokens[0] or ":" in tokens[0]:
            continue
        values = (tokens[0].lower(), tokens[1].lower(), tokens[2].lower())
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[str, str, str]], source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible NetLink report "
              f"(frame ok/valid, state "
              f"idle/dialing/answering/connected/disconnected, "
              f"PPP idle/negotiating/established/failed) in {source}")
        return 1
    connected = [r for r in reports if r[1] == "connected" and r[2] == "established"]
    if not connected:
        print(f"FAIL: plausible NetLink report(s) seen in {source} "
              f"but no connected report with an established PPP stage")
        return 1
    frames = sorted({r[0] for r in reports})
    states = sorted({r[1] for r in reports})
    ppps = sorted({r[2] for r in reports})
    print(f"PASS: {len(reports)} NetLink report(s) from {source} "
          f"({len(connected)} connected/established) "
          f"(frame: {', '.join(frames)}, "
          f"state: {', '.join(states)}, "
          f"ppp: {', '.join(ppps)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="ESP32 NetLink-core check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check NetLink reports "
              f"(frame ok/valid, state "
              f"idle/dialing/answering/connected/disconnected, "
              f"PPP idle/negotiating/established/failed) from {target}. "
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
