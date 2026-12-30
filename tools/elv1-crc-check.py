#!/usr/bin/env python3
"""Check CRC16-CCITT reports from an ELV1 serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Lines are anchored on an `ELV1-CRC` / `CRC` token. A labeled report
states the frame length, the computed CRC, the expected CRC, and an
ok/fail result (`length=` / `len=`, `computed=` / `calc=`,
`expected=` / `received=`, `result=` / `status=`). A summary line
instead states ok/fail counts (`ok=` / `fail=`). A hex dump line
carries the raw frame bytes, space-separated or contiguous, and the
CRC-16/CCITT is recomputed over all but the trailing two bytes
(poly 0x1021, init 0x0000, non-reflected, no final xor) and compared
with the trailing little-endian CRC. A candidate line with length 0,
a CRC mismatch, an inconsistent ok/fail result, or bad hex fails the
whole check. PASS when at least one valid report is seen and no
candidate line is invalid. Exit codes: 0 = PASS, 1 = FAIL,
2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:ELV1-CRC|CRC)\b")
_LENGTH_RE = re.compile(
    r"(?i)\b(?:length|len|frame_length|frame_len|size)\s*[:=]\s*([^\s,;]+)")
_COMPUTED_RE = re.compile(
    r"(?i)\b(?:computed|crc_computed|computed_crc|calc|calculated|"
    r"crc_calc)\s*[:=]\s*([^\s,;]+)")
_CRC_RE = re.compile(r"(?i)\b(?:crc16|crc|checksum)\s*[:=]\s*([^\s,;]+)")
_EXPECTED_RE = re.compile(
    r"(?i)\b(?:expected|crc_expected|expected_crc|received|trailing|"
    r"rcvd)\s*[:=]\s*([^\s,;]+)")
_RESULT_RE = re.compile(
    r"(?i)\b(?:result|status|verdict)\s*[:=]\s*([^\s,;]+)")
_OK_RE = re.compile(
    r"(?i)\b(?:ok|ok_count|pass|pass_count|passed)\s*[:=]\s*([^\s,;]+)")
_FAIL_RE = re.compile(
    r"(?i)\b(?:fail|fail_count|failed)\s*[:=]\s*([^\s,;]+)")
_HEX_LABEL_RE = re.compile(
    r"(?i)\b(?:data|frame|hex|bytes|payload)\s*[:=]\s*(\S*)")
_BYTE_TOK_RE = re.compile(r"^(?:0x)?[0-9A-Fa-f]{2}$")
_LONG_HEX_RE = re.compile(r"^(?:0x)?[0-9A-Fa-f]{4,}$")
_OK_WORDS = {"ok", "pass", "valid", "true", "yes", "match", "matches"}
_FAIL_WORDS = {"fail", "bad", "mismatch", "mismatched", "invalid",
               "false", "no"}


def _parse_int(value: str) -> int | None:
    text = value.strip()
    try:
        if text.lower().startswith("0x"):
            return int(text, 16)
        return int(text, 10)
    except ValueError:
        return None


def _crc16(data: bytes) -> int:
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else crc << 1
    return crc & 0xFFFF


def _hex_tokens(rest: str) -> list[str] | None:
    label = _HEX_LABEL_RE.search(rest)
    if label:
        tokens = [label.group(1)] if label.group(1) else []
        tokens.extend(rest[label.end():].split())
        return tokens
    tokens = rest.split()
    for idx, token in enumerate(tokens):
        if (_BYTE_TOK_RE.match(token) or _LONG_HEX_RE.match(token)
                or token.lower().startswith("0x")):
            return tokens[idx:]
    return None


def _decode_hex(tokens: list[str]) -> bytes | None:
    data = bytearray()
    for token in tokens:
        if _BYTE_TOK_RE.match(token):
            data.append(int(token, 16))
        elif _LONG_HEX_RE.match(token):
            hex_text = token.removeprefix("0x").removeprefix("0X")
            if len(hex_text) % 2:
                return None
            data.extend(int(hex_text[i:i + 2], 16)
                        for i in range(0, len(hex_text), 2))
        else:
            return None
    return bytes(data)


def _parse_hex(tokens: list[str]):
    data = _decode_hex(tokens)
    if data is None:
        return ("invalid", "bad hex")
    if len(data) == 0:
        return ("invalid", "length 0")
    if len(data) < 3:
        return ("invalid",
                f"frame length {len(data)} < 3 (need payload + 2 CRC bytes)")
    computed = _crc16(data[:-2])
    expected = data[-2] | (data[-1] << 8)
    if computed != expected:
        return ("invalid",
                f"CRC mismatch: computed 0x{computed:04X} "
                f"!= expected 0x{expected:04X} (length {len(data)})")
    return ("valid", ("hex", len(data), computed, expected))


def _parse_labeled(rest: str):
    length_m = _LENGTH_RE.search(rest)
    computed_m = _COMPUTED_RE.search(rest)
    if not computed_m:
        computed_m = _CRC_RE.search(rest)
    expected_m = _EXPECTED_RE.search(rest)
    if not expected_m and computed_m is not None and _COMPUTED_RE.search(rest):
        expected_m = _CRC_RE.search(rest)
    result_m = _RESULT_RE.search(rest)
    if not (length_m or computed_m or expected_m or result_m):
        return None
    if not (length_m and computed_m and expected_m and result_m):
        missing = [label for label, found in
                   (("length", length_m), ("computed", computed_m),
                    ("expected", expected_m), ("result", result_m))
                   if not found]
        return ("invalid", f"missing field(s): {', '.join(missing)}")
    length = _parse_int(length_m.group(1))
    if length is None or length < 0:
        return ("invalid", f"bad length: {length_m.group(1).strip()!r}")
    if length == 0:
        return ("invalid", "length 0")
    computed = _parse_int(computed_m.group(1))
    if computed is None or not 0 <= computed <= 0xFFFF:
        return ("invalid", f"bad computed CRC: {computed_m.group(1).strip()!r}")
    expected = _parse_int(expected_m.group(1))
    if expected is None or not 0 <= expected <= 0xFFFF:
        return ("invalid", f"bad expected CRC: {expected_m.group(1).strip()!r}")
    result = result_m.group(1).strip().lower()
    if result in _OK_WORDS:
        ok = True
    elif result in _FAIL_WORDS:
        ok = False
    else:
        return ("invalid", f"bad result: {result_m.group(1).strip()!r}")
    if ok != (computed == expected):
        return ("invalid",
                f"result {result_m.group(1).strip()!r} inconsistent with "
                f"computed 0x{computed:04X} vs expected 0x{expected:04X}")
    return ("valid", ("report", length, computed, expected))


def _parse_summary(rest: str):
    ok_m = _OK_RE.search(rest)
    fail_m = _FAIL_RE.search(rest)
    if not (ok_m or fail_m):
        return None
    counts = {}
    for label, match in (("ok", ok_m), ("fail", fail_m)):
        if match is None:
            continue
        value = _parse_int(match.group(1))
        if value is None or value < 0:
            return ("invalid",
                    f"bad {label} count: {match.group(1).strip()!r}")
        counts[label] = value
    return ("valid", ("summary", counts.get("ok", 0), counts.get("fail", 0)))


def _parse_line(line: str):
    dev_m = _DEV_RE.search(line)
    if not dev_m:
        return None
    rest = line[dev_m.end():]
    if (_HEX_LABEL_RE.search(rest)
            or (_LENGTH_RE.search(rest) is None
                and _COMPUTED_RE.search(rest) is None
                and _CRC_RE.search(rest) is None
                and _EXPECTED_RE.search(rest) is None
                and _RESULT_RE.search(rest) is None
                and _OK_RE.search(rest) is None
                and _FAIL_RE.search(rest) is None)):
        tokens = _hex_tokens(rest)
        if tokens is not None:
            return _parse_hex(tokens)
    labeled = _parse_labeled(rest)
    if labeled is not None:
        return labeled
    return _parse_summary(rest)


def find_reports(text: str):
    valid = []
    invalid = []
    for line in text.splitlines():
        parsed = _parse_line(line)
        if not parsed:
            continue
        kind, payload = parsed
        if kind == "valid":
            valid.append(payload)
        else:
            invalid.append(f"{payload} :: {line.strip()}")
    return valid, invalid


def report(valid, invalid, source: str) -> int:
    if invalid:
        print(f"FAIL: {len(invalid)} invalid CRC report(s) in {source}")
        for reason in invalid:
            print(f"  {reason}")
        return 1
    if not valid:
        print(f"FAIL: no valid CRC report (length, computed/expected CRC, "
              f"ok/fail) in {source}")
        return 1
    kinds = sorted({r[0] for r in valid})
    ok_total = sum(1 for r in valid if r[0] != "summary") + sum(
        r[1] for r in valid if r[0] == "summary")
    fail_total = sum(r[2] for r in valid if r[0] == "summary")
    print(f"PASS: {len(valid)} CRC report(s) from {source} "
          f"(kinds: {', '.join(kinds)}, ok={ok_total} fail={fail_total})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="CRC16-CCITT check from serial output.")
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
        print(f"[dry-run] Would check CRC16-CCITT reports (frame length, "
              f"computed/expected CRC, ok/fail) from {target}. "
              f"No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except (OSError, UnicodeDecodeError) as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        valid, invalid = find_reports(text)
        return report(valid, invalid, args.file)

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
        valid, invalid = find_reports("".join(chunks))
        return report(valid, invalid, args.port)
    except (serial.SerialException, ValueError) as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
