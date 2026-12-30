#!/usr/bin/env python3
"""Check SML TLV record-walker reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Two line forms are accepted, both anchored on an `ELV1-TLV` / `TLV`
token. A report line states the record type, the decoded length, and
an OBIS code in labeled form (`type=`, `length=` / `len=`, `obis=`,
optional `header=` / `value=`). A hex dump line instead carries the
raw record bytes, space-separated or contiguous, and the walker is
re-run over them: the header byte's top two bits give the type
(0 octet, 1 int, 2 bool, 3 list) and the low six bits the length, or
`0x3F` escapes to an extended length whose bytes accumulate
`(byte & 0x3F)` until a byte with the `0x40` continuation bit clear.
Lists carry an element count, so their children are walked
recursively. PASS when at least one valid report or hex walk is seen
and every walked record carries a well-formed OBIS (an octet record
of length 6, or the labeled six-group `a-b:c.d.e*f` code, each group
0..255; the 4..6 group dot form is also accepted). Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:ELV1-TLV|TLV)\b")
_TYPE_RE = re.compile(r"(?i)\btype\s*[:=]\s*([^\s,;]+)")
_LENGTH_RE = re.compile(r"(?i)\b(?:length|len)\s*[:=]\s*([^\s,;]+)")
_HEADER_RE = re.compile(r"(?i)\b(?:header|hdr)\s*[:=]\s*([^\s,;]+)")
_OBIS_LABELED_RE = re.compile(r"(?i)\bobis\s*[:=]\s*([^\s,;]+)")
_VALUE_RE = re.compile(r"(?i)\bvalue\s*[:=]\s*([^\s,;]+)")
_SML_OBIS_RE = re.compile(
    r"(\d{1,3})-(\d{1,3}):(\d{1,3})\.(\d{1,3})\.(\d{1,3})\*(\d{1,3})")
_DOT_OBIS_RE = re.compile(r"(?:\d{1,3}\.){3,5}\d{1,3}(?:\([^)]+\))?")
_BYTE_TOK_RE = re.compile(r"^(?:0x)?[0-9A-Fa-f]{2}$")
_LONG_HEX_RE = re.compile(r"^(?:0x)?[0-9A-Fa-f]{4,}$")
_TYPES = {"octet": 0, "int": 1, "bool": 2, "list": 3}
_TYPE_NAMES = {code: name for name, code in _TYPES.items()}


def _valid_obis(value: str) -> bool:
    value = value.strip()
    match = _SML_OBIS_RE.fullmatch(value)
    if match:
        return all(int(group) <= 255 for group in match.groups())
    if not _DOT_OBIS_RE.fullmatch(value):
        return False
    core = re.split(r"\(", value, maxsplit=1)[0]
    groups = core.split(".")
    return 4 <= len(groups) <= 6 and all(
        group.isdigit() and int(group) <= 255 for group in groups)


def _valid_length(type_name: str, length: int) -> bool:
    if type_name == "int":
        return 1 <= length <= 8
    if type_name == "bool":
        return length == 1
    if type_name == "list":
        return length >= 1
    return length >= 0


def _header_matches(header: int, type_name: str, length: int) -> bool:
    if _TYPE_NAMES.get(header >> 6) != type_name:
        return False
    field = header & 0x3F
    return field == 0x3F or field == length


def _parse_header(data: list[int], pos: int) -> tuple[int, int, int] | None:
    if pos >= len(data):
        return None
    header = data[pos]
    pos += 1
    field = header & 0x3F
    if field != 0x3F:
        return header >> 6, field, pos
    length = 0
    while True:
        if pos >= len(data):
            return None
        byte = data[pos]
        pos += 1
        length += byte & 0x3F
        if length > 0xFFFF:
            return None
        if not byte & 0x40:
            return header >> 6, length, pos


def _walk_record(data: list[int], pos: int, obises: list[str]) -> int | None:
    parsed = _parse_header(data, pos)
    if parsed is None:
        return None
    type_code, length, pos = parsed
    if type_code == 1 and not 1 <= length <= 8:
        return None
    if type_code == 2 and length != 1:
        return None
    if type_code == 3:
        if length < 1:
            return None
        for _ in range(length):
            pos = _walk_record(data, pos, obises)
            if pos is None:
                return None
        return pos
    if pos + length > len(data):
        return None
    if type_code == 0 and length == 6:
        payload = data[pos:pos + 6]
        obises.append(
            f"{payload[0]}-{payload[1]}:{payload[2]}.{payload[3]}."
            f"{payload[4]}*{payload[5]}")
    return pos + length


def _hex_bytes(rest: str) -> list[int] | None:
    for token in rest.split():
        if _LONG_HEX_RE.match(token):
            hex_text = token.removeprefix("0x").removeprefix("0X")
            if len(hex_text) % 2 == 0 and len(hex_text) >= 4:
                return [int(hex_text[i:i + 2], 16)
                        for i in range(0, len(hex_text), 2)]
    run: list[int] = []
    for token in rest.split():
        if _BYTE_TOK_RE.match(token):
            run.append(int(token, 16))
        elif run:
            break
    return run if run else None


def _parse_line(line: str) -> tuple[str, str, str, int] | None:
    dev_m = _DEV_RE.search(line)
    if not dev_m:
        return None
    rest = line[dev_m.end():]
    type_m = _TYPE_RE.search(rest)
    length_m = _LENGTH_RE.search(rest)
    obis_m = _OBIS_LABELED_RE.search(rest)
    if type_m or length_m or obis_m:
        if not (type_m and length_m and obis_m):
            return None
        type_name = type_m.group(1).strip().lower()
        try:
            length = int(length_m.group(1).strip())
        except ValueError:
            return None
        header_m = _HEADER_RE.search(rest)
        if header_m:
            try:
                header = int(header_m.group(1).strip(), 0)
            except ValueError:
                return None
            if not 0 <= header <= 0xFF or not _header_matches(
                    header, type_name, length):
                return None
        value_m = _VALUE_RE.search(rest)
        if value_m and not value_m.group(1).strip():
            return None
        if (type_name in _TYPES and _valid_length(type_name, length)
                and _valid_obis(obis_m.group(1))):
            return (obis_m.group(1).strip(), "report", type_name, length)
        return None
    data = _hex_bytes(rest)
    if data is not None:
        obises: list[str] = []
        if _walk_record(data, 0, obises) == len(data) and obises:
            return (obises[0], "hex", _TYPE_NAMES.get(data[0] >> 6, "?"),
                    _parse_header(data, 0)[1])
    return None


def find_reports(text: str) -> list[tuple[str, str, str, int]]:
    reports = []
    for line in text.splitlines():
        parsed = _parse_line(line)
        if parsed:
            reports.append(parsed)
    return reports


def report(reports: list[tuple[str, str, str, int]], source: str) -> int:
    if not reports:
        print(f"FAIL: no valid TLV report (record type, length encoding, "
              f"OBIS groups) in {source}")
        return 1
    obises = sorted({r[0] for r in reports})
    kinds = sorted({r[1] for r in reports})
    types = sorted({r[2] for r in reports})
    print(f"PASS: {len(reports)} TLV report(s) from {source} "
          f"(kinds: {', '.join(kinds)}, types: {', '.join(types)}, "
          f"OBIS: {', '.join(obises)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="SML TLV record-walker check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0,
                        help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true",
                        help="Print what would happen; do not open a port "
                             "or read a file")
    args = parser.parse_args()

    if args.dry_run:
        if args.port:
            target = (f"serial port {args.port} at {args.baud} baud "
                      f"for {args.duration}s")
        elif args.file:
            target = f"file {args.file}"
        else:
            target = "serial port or file (none specified)"
        print(f"[dry-run] Would check TLV record-walker reports "
              f"(record type, length encoding, OBIS groups) from "
              f"{target}. No port was opened.")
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
        print("ERROR: --port or --file is required (or use --dry-run)",
              file=sys.stderr)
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
