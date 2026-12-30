#!/usr/bin/env python3
"""Check SML (Smart Message Language) frame reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Two line forms are accepted, both anchored on an `SML` / `ELV1-SML`
token. A report line states the frame start sequence, the frame end
sequence, and the CRC-16 result, plus an OBIS code, in labeled form
(`start=`, `end=`, `crc=` / `crc16=`, `obis=`, optional `value=`) or
as bare status words (`start ok end ok crc ok`). A hex dump line
instead carries the raw frame bytes, space-separated or contiguous,
and the CRC-16 is recomputed over the start sequence through the
`0x0A` end byte (poly 0x1021, init 0x0000, non-reflected, no final
xor) and compared with the trailing little-endian CRC; the length
field, transport divisor `01 01`, start byte `0x76`, end byte
`0x0A`, and both `1B 1B 1B 1B` sequences must also match. An OBIS
code is the SML six-group form `a-b:c.d.e*f` (each group 0..255) or
the legacy 4..6 group dot form, with an optional `(unit)` suffix.
PASS when at least one valid report or hex frame is seen. Exit
codes: 0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:ELV1-SML|SML)\b")
_START_RE = re.compile(
    r"(?i)\b(?:start_seq|frame_start|start_marker|start)\s*[:=]\s*([^\s,;]+)")
_END_RE = re.compile(
    r"(?i)\b(?:end_seq|frame_end|end_marker|end)\s*[:=]\s*([^\s,;]+)")
_CRC_RE = re.compile(
    r"(?i)\b(?:crc16|crc|checksum)\s*[:=]\s*([^\s,;]+)")
_OBIS_LABELED_RE = re.compile(r"(?i)\bobis\s*[:=]\s*([^\s,;]+)")
_VALUE_RE = re.compile(r"(?i)\bvalue\s*[:=]\s*([^\s,;]+)")
_OBIS_TOKEN_RE = re.compile(
    r"\b\d{1,3}-\d{1,3}:\d{1,3}\.\d{1,3}\.\d{1,3}\*\d{1,3}\b"
    r"|\b(?:\d{1,3}\.){3,5}\d{1,3}\b")
_SML_OBIS_RE = re.compile(
    r"(\d{1,3})-(\d{1,3}):(\d{1,3})\.(\d{1,3})\.(\d{1,3})\*(\d{1,3})")
_DOT_OBIS_RE = re.compile(r"(?:\d{1,3}\.){3,5}\d{1,3}(?:\([^)]+\))?")
_BYTE_TOK_RE = re.compile(r"^(?:0x)?[0-9A-Fa-f]{2}$")
_LONG_HEX_RE = re.compile(r"^(?:0x)?[0-9A-Fa-f]{36,}$")
_OK_WORDS = {"ok", "pass", "valid", "true", "yes"}
_START_HEX = {"1b1b1b1b"}
_END_HEX = {"1b1b1b1b", "0a", "0a1b1b1b1b"}


def _status_ok(value: str, hex_values: set[str]) -> bool:
    if value.lower() in _OK_WORDS:
        return True
    normalized = (value.lower().removeprefix("0x")
                  .replace(":", "").replace("-", ""))
    return normalized in hex_values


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


def _crc16(data: bytes) -> int:
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else crc << 1
    return crc & 0xFFFF


def _hex_bytes(rest: str) -> list[int] | None:
    for token in rest.split():
        if _LONG_HEX_RE.match(token):
            hex_text = token.removeprefix("0x").removeprefix("0X")
            if len(hex_text) % 2 == 0:
                return [int(hex_text[i:i + 2], 16)
                        for i in range(0, len(hex_text), 2)]
    run: list[int] = []
    for token in rest.split():
        if _BYTE_TOK_RE.match(token):
            run.append(int(token, 16))
        elif run:
            break
    return run if len(run) >= 18 else None


def _valid_hex_frame(data: list[int]) -> bool:
    if len(data) < 18 or data[:4] != [0x1B] * 4 or data[-4:] != [0x1B] * 4:
        return False
    declared = data[4] | (data[5] << 8) | (data[6] << 16) | (data[7] << 24)
    if declared < 6 or declared != len(data) - 12:
        return False
    if data[8:10] != [0x01, 0x01] or data[10] != 0x76 or data[-7] != 0x0A:
        return False
    received = data[-6] | (data[-5] << 8)
    return received == _crc16(bytes(data[:-6]))


def _find_obis(rest: str) -> str | None:
    for match in _OBIS_TOKEN_RE.finditer(rest):
        if _valid_obis(match.group(0)):
            return match.group(0)
    return None


def _scan_status(tokens: list[str], labels: set[str]) -> bool:
    for idx, token in enumerate(tokens[:-1]):
        if token.lower() in labels and tokens[idx + 1].lower() in _OK_WORDS:
            return True
    return False


def _parse_line(line: str) -> tuple[str, str] | None:
    dev_m = _DEV_RE.search(line)
    if not dev_m:
        return None
    rest = line[dev_m.end():]
    data = _hex_bytes(rest)
    if data is not None:
        obis = _find_obis(rest)
        if obis and _valid_hex_frame(data):
            return (obis, "hex")
        return None
    start_m = _START_RE.search(rest)
    end_m = _END_RE.search(rest)
    crc_m = _CRC_RE.search(rest)
    obis_m = _OBIS_LABELED_RE.search(rest)
    if start_m or end_m or crc_m or obis_m:
        if not (start_m and end_m and crc_m and obis_m):
            return None
        value_m = _VALUE_RE.search(rest)
        if value_m and not value_m.group(1).strip():
            return None
        if (_status_ok(start_m.group(1), _START_HEX)
                and _status_ok(end_m.group(1), _END_HEX)
                and _status_ok(crc_m.group(1), set())
                and _valid_obis(obis_m.group(1))):
            return (obis_m.group(1).strip(), "report")
        return None
    tokens = [tok.strip(",;") for tok in rest.split()]
    obis = _find_obis(rest)
    if (obis and _scan_status(tokens, {"start", "start_seq", "frame_start"})
            and _scan_status(tokens, {"end", "end_seq", "frame_end"})
            and _scan_status(tokens, {"crc", "crc16", "checksum"})):
        return (obis, "report")
    return None


def find_reports(text: str) -> list[tuple[str, str]]:
    reports = []
    for line in text.splitlines():
        parsed = _parse_line(line)
        if parsed:
            reports.append(parsed)
    return reports


def report(reports: list[tuple[str, str]], source: str) -> int:
    if not reports:
        print(f"FAIL: no valid SML report (frame start/end, CRC16 ok, "
              f"valid OBIS) in {source}")
        return 1
    obises = sorted({r[0] for r in reports})
    kinds = sorted({r[1] for r in reports})
    print(f"PASS: {len(reports)} SML report(s) from {source} "
          f"(kinds: {', '.join(kinds)}, OBIS: {', '.join(obises)}, "
          f"frame start/end present, CRC16 ok)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="SML frame check from serial output.")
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
        print(f"[dry-run] Would check SML frame reports (frame start/end, "
              f"CRC16 ok, valid OBIS) from {target}. No port was opened.")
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
