#!/usr/bin/env python3
"""Check ghostlight node reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `GHOSTLIGHT` / `NODE` / `RS485` lines reporting a node id
(1..255), a heartbeat marker, an RS485 frame report, and the W5500
link state. Labeled forms use node= / id=, heartbeat=, rs485=, and
link=. The positional form is
`GHOSTLIGHT node=7 heartbeat ok rs485 ch0 16 bytes link up`.
Plausible when the node id is 1..255, a heartbeat marker is
present/ok/alive/true, an RS485 frame report with channel 0..1 and
byte count 1..256 is present, and the link reads up/ok; PASS when
at least one plausible report is seen and at least one heartbeat is
present. Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port
or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:GHOSTLIGHT|NODE|RS485)\b")
_INT_RE = re.compile(r"^-?\d+$")
_KEY_VALUE_RE = re.compile(
    r"(?i)^(node|id|heartbeat|rs485|link)(?:=|:)(.*)$")
_CHANNEL_RE = re.compile(r"(?i)^(?:ch|chan|channel)(\d+)$")
_RS485_SPEC_RE = re.compile(
    r"(?i)^(?:ch|chan|channel)?(\d+)[\s:,\-=](-?\d+)(?:bytes?|b)?$")
_RS485_SINGLE_RE = re.compile(r"(?i)^(?:ch|chan|channel)?(\d+)$")
_COUNT_RE = re.compile(r"(?i)^(-?\d+)(?:bytes?|b)?$")
_RS485_CANON_RE = re.compile(r"^ch(\d+):(-?\d+)$")
_BARE_KEYS = {"node": "node", "id": "node", "heartbeat": "heartbeat",
              "rs485": "rs485", "link": "link"}
_HEARTBEAT_OK = {"present", "ok", "alive", "true"}
_HEARTBEAT_BAD = {"false", "missing", "down", "dead", "absent", "no", "off"}
_LINK_UP = {"up", "ok", "true", "on"}
_LINK_DOWN = {"down", "false", "off"}
_BYTES_WORDS = {"bytes", "byte", "b"}


def _parse_count(tok: str) -> int | None:
    m = _COUNT_RE.fullmatch(tok)
    return int(m.group(1)) if m else None


def _parse_rs485_first(first: str, tokens: list[str], next_i: int):
    """Parse a frame spec starting at `first`, looking ahead in `tokens`.

    Returns (canonical "ch<channel>:<count>" or None, next index).
    """
    m = _RS485_SPEC_RE.fullmatch(first)
    if m:
        return f"ch{int(m.group(1))}:{int(m.group(2))}", next_i
    m = _RS485_SINGLE_RE.fullmatch(first)
    if not m:
        return None, next_i
    channel = int(m.group(1))
    if next_i < len(tokens):
        count = _parse_count(tokens[next_i])
        if count is not None:
            after = next_i + 1
            if after < len(tokens) and tokens[after].lower() in _BYTES_WORDS:
                after += 1
            return f"ch{channel}:{count}", after
    return None, next_i


def _plausible(node: str | None, heartbeat: bool, rs485: str | None,
               link: bool) -> bool:
    if node is None or not _INT_RE.fullmatch(node) or not 1 <= int(node) <= 255:
        return False
    if not heartbeat or not link or rs485 is None:
        return False
    m = _RS485_CANON_RE.fullmatch(rs485)
    if not m:
        return False
    return 0 <= int(m.group(1)) <= 1 and 1 <= int(m.group(2)) <= 256


def _token_values(rest: str):
    node = None
    heartbeat = False
    rs485 = None
    link = False
    tokens = [tok.strip(",;") for tok in rest.split()]
    i = 0
    while i < len(tokens):
        tok = tokens[i]
        kv_m = _KEY_VALUE_RE.match(tok)
        if kv_m:
            field = _BARE_KEYS[kv_m.group(1).lower()]
            value = kv_m.group(2).strip()
            if field == "node":
                if value:
                    node = value
                elif i + 1 < len(tokens):
                    node = tokens[i + 1]
                    i += 1
            elif field == "heartbeat":
                if value:
                    heartbeat = value.lower() in _HEARTBEAT_OK
                elif i + 1 < len(tokens) and tokens[i + 1].lower() in (
                        _HEARTBEAT_OK | _HEARTBEAT_BAD):
                    heartbeat = tokens[i + 1].lower() in _HEARTBEAT_OK
                    i += 1
                else:
                    heartbeat = True
            elif field == "link":
                if value:
                    link = value.lower() in _LINK_UP
                elif i + 1 < len(tokens) and tokens[i + 1].lower() in (
                        _LINK_UP | _LINK_DOWN):
                    link = tokens[i + 1].lower() in _LINK_UP
                    i += 1
                else:
                    link = False
            elif field == "rs485":
                if value:
                    rs485, i = _parse_rs485_first(value, tokens, i + 1)
                elif i + 1 < len(tokens):
                    rs485, i = _parse_rs485_first(tokens[i + 1], tokens, i + 2)
                else:
                    rs485 = None
                    i += 1
                continue
            i += 1
            continue
        field = _BARE_KEYS.get(tok.lower())
        if field is not None:
            if field == "node":
                if i + 1 < len(tokens):
                    node = tokens[i + 1]
                    i += 2
                else:
                    i += 1
            elif field == "heartbeat":
                if i + 1 < len(tokens) and tokens[i + 1].lower() in (
                        _HEARTBEAT_OK | _HEARTBEAT_BAD):
                    heartbeat = tokens[i + 1].lower() in _HEARTBEAT_OK
                    i += 2
                else:
                    heartbeat = True
                    i += 1
            elif field == "link":
                if i + 1 < len(tokens) and tokens[i + 1].lower() in (
                        _LINK_UP | _LINK_DOWN):
                    link = tokens[i + 1].lower() in _LINK_UP
                    i += 2
                else:
                    link = False
                    i += 1
            elif field == "rs485":
                if i + 1 < len(tokens):
                    rs485, i = _parse_rs485_first(tokens[i + 1], tokens, i + 2)
                else:
                    rs485 = None
                    i += 1
            continue
        if _CHANNEL_RE.fullmatch(tok) or _RS485_SPEC_RE.fullmatch(tok):
            rs485, i = _parse_rs485_first(tok, tokens, i + 1)
            continue
        i += 1
    return (node, heartbeat, rs485, link)


def find_reports(text: str) -> list[tuple[str, bool, str | None, bool]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device words are not
        # read as data.
        rest = line[dev_m.end():]
        values = _token_values(rest)
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[str, bool, str | None, bool]],
           source: str) -> int:
    if not reports or not any(r[1] for r in reports):
        print(f"FAIL: no plausible ghostlight report (node 1..255, "
              f"heartbeat present/ok/alive/true, RS485 channel 0..1 "
              f"with byte count 1..256, link up/ok) in {source}")
        return 1
    nodes = sorted({r[0] for r in reports}, key=int)
    frames = sorted({r[2] for r in reports if r[2] is not None})
    print(f"PASS: {len(reports)} ghostlight report(s) from {source} "
          f"(nodes: {', '.join(nodes)}, heartbeat: present, "
          f"RS485: {', '.join(frames)}, link: up)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Ghostlight node check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check ghostlight reports (node 1..255, "
              f"heartbeat present/ok/alive/true, RS485 channel 0..1 "
              f"with byte count 1..256, link up/ok) from {target}. "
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
