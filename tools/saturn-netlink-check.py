#!/usr/bin/env python3
"""Check Saturn NetLink dial/answer and PPP reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `SATURN-NETLINK` lines reporting a dial string, a
dial/answer state, and a PPP negotiation stage. A dial string is an
AT dial command (`ATDT` / `ATDP` followed by a number) or a bare
number: at least three digits, optional leading `+`, and only
digits plus `, - . ( ) * # ;` separators. The state is
idle / dialing / answering / connected / disconnected / error and
the PPP stage is idle / negotiating / lcp / authentication / ipcp /
established / failed. Labeled forms use dial= / dial_string=,
state=, and ppp= / stage= / negotiation=. The positional form is
`SATURN-NETLINK ATDT0912345678 dialing negotiating`. PASS when at
least one valid report is seen and at least one report reaches a
connected state with an established PPP stage. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\bSATURN-NETLINK\b")
_DIAL_RE = re.compile(
    r"(?i)\b(?:dial_string|dial)\s*[:=]\s*([^\s,;]+)")
_STATE_RE = re.compile(r"(?i)\bstate\s*[:=]\s*([^\s,;]+)")
_PPP_RE = re.compile(
    r"(?i)\b(?:ppp|negotiation|stage)\s*[:=]\s*([^\s,;]+)")
_AT_DIAL_RE = re.compile(r"(?i)^ATD[TP](\+?[0-9][0-9,.\-()*#;]*)$")
_BARE_DIAL_RE = re.compile(r"^\+?[0-9][0-9,.\-()*#;]*$")
_STATES = {"idle", "dialing", "answering", "connected", "disconnected", "error"}
_PPP_STAGES = {
    "idle", "negotiating", "lcp", "authentication", "ipcp",
    "established", "failed",
}


def _valid_dial(value: str) -> bool:
    match = _AT_DIAL_RE.match(value) or _BARE_DIAL_RE.match(value)
    if not match:
        return False
    number = match.group(1) if match.lastindex else value
    return sum(char.isdigit() for char in number) >= 3


def _plausible(dial: str, state: str, ppp: str) -> bool:
    return (
        _valid_dial(dial)
        and state.lower() in _STATES
        and ppp.lower() in _PPP_STAGES
    )


def find_reports(text: str) -> list[tuple[str, str, str]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        rest = line[dev_m.end():]
        dial_m = _DIAL_RE.search(rest)
        state_m = _STATE_RE.search(rest)
        ppp_m = _PPP_RE.search(rest)
        if dial_m or state_m or ppp_m:
            if not (dial_m and state_m and ppp_m):
                continue
            values = (
                dial_m.group(1).strip(",;"),
                state_m.group(1).strip(",;").lower(),
                ppp_m.group(1).strip(",;").lower(),
            )
            if _plausible(*values):
                reports.append(values)
            continue
        tokens = [tok.strip(",;") for tok in rest.split()]
        if len(tokens) < 3 or "=" in tokens[0] or ":" in tokens[0]:
            continue
        values = (tokens[0], tokens[1].lower(), tokens[2].lower())
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[str, str, str]], source: str) -> int:
    if not reports:
        print(f"FAIL: no valid Saturn NetLink report (valid dial string, "
              f"state idle/dialing/answering/connected/disconnected/error, "
              f"PPP idle/negotiating/lcp/authentication/ipcp/established/"
              f"failed) in {source}")
        return 1
    connected = [r for r in reports if r[1] == "connected" and r[2] == "established"]
    if not connected:
        print(f"FAIL: valid Saturn NetLink report(s) seen in {source} "
              f"but no connected report with an established PPP stage")
        return 1
    dials = sorted({r[0] for r in reports})
    states = sorted({r[1] for r in reports})
    ppps = sorted({r[2] for r in reports})
    print(f"PASS: {len(reports)} Saturn NetLink report(s) from {source} "
          f"({len(connected)} connected/established) "
          f"(dial: {', '.join(dials)}, "
          f"state: {', '.join(states)}, "
          f"ppp: {', '.join(ppps)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Saturn NetLink dial/answer and PPP check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        if args.port:
            target = f"serial port {args.port} at {args.baud} baud for {args.duration}s"
        elif args.file:
            target = f"file {args.file}"
        else:
            target = "serial port or file (none specified)"
        print(f"[dry-run] Would check Saturn NetLink dial/answer reports "
              f"(valid dial string, state "
              f"idle/dialing/answering/connected/disconnected/error, "
              f"PPP idle/negotiating/lcp/authentication/ipcp/established/"
              f"failed) from {target}. No port was opened.")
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

    if args.baud <= 0:
        print(f"ERROR: invalid baud {args.baud}", file=sys.stderr)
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
