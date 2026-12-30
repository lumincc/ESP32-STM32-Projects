#!/usr/bin/env python3
"""Check SML frame boundary reports from an ELV1 serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Lines are anchored on an `ELV1-FRAME` / `FRAME` token. A labeled
report states the start marker, the end marker, and the frame
length, in `start=` / `end=` / `length=` form (aliases:
`start_marker=` / `frame_start=`, `end_marker=` / `frame_end=`,
`len=` / `frame_length=` / `size=`) or as bare status words
(`start ok end ok length 42`). A marker value is valid when it
reads ok/pass/valid/true/yes/found/present, or when its hex
matches the full marker (`1B 1B 1B 1B 01` for the start,
`1B 1B 1B 1B 1A` for the end, with `0x`, `:`, `-` and `_`
separators ignored). A hex dump line instead carries the raw
bytes, space-separated or contiguous, and the first start marker
and the first end marker after it are located in the byte stream;
the frame length is the byte count from the start of the start
marker through the end of the end marker, and at least one byte
must sit between the markers. A candidate line with a missing
start marker, a missing end marker, a bad marker, a length of 0,
a bad length, or bad hex fails the whole check. PASS when at
least one valid report is seen and no candidate line is invalid.
Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or
file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:ELV1-FRAME|FRAME)\b")
_START_RE = re.compile(
    r"(?i)\b(?:start_marker|frame_start|start_seq|start)\s*[:=]\s*([^\s,;]+)")
_END_RE = re.compile(
    r"(?i)\b(?:end_marker|frame_end|end_seq|end)\s*[:=]\s*([^\s,;]+)")
_LENGTH_RE = re.compile(
    r"(?i)\b(?:frame_length|frame_len|length|len|size)\s*[:=]\s*([^\s,;]+)")
_RESULT_RE = re.compile(
    r"(?i)\b(?:result|status|verdict)\s*[:=]\s*([^\s,;]+)")
_HEX_LABEL_RE = re.compile(
    r"(?i)\b(?:data|frame|hex|bytes|payload)\s*[:=]\s*(\S*)")
_BYTE_TOK_RE = re.compile(r"^(?:0x)?[0-9A-Fa-f]{2}$")
_LONG_HEX_RE = re.compile(r"^(?:0x)?[0-9A-Fa-f]{4,}$")
_START_HEX = "1b1b1b1b01"
_END_HEX = "1b1b1b1b1a"
_START_BYTES = bytes.fromhex(_START_HEX)
_END_BYTES = bytes.fromhex(_END_HEX)
_MARKER_OK = {"ok", "pass", "valid", "true", "yes", "found", "present"}
_RESULT_OK = {"ok", "pass", "valid", "true", "yes"}
_START_LABELS = {"start", "start_marker", "frame_start", "start_seq"}
_END_LABELS = {"end", "end_marker", "frame_end", "end_seq"}
_LENGTH_LABELS = {"length", "len", "frame_length", "frame_len", "size"}


def _parse_int(value: str) -> int | None:
    text = value.strip()
    try:
        if text.lower().startswith("0x"):
            return int(text, 16)
        return int(text, 10)
    except ValueError:
        return None


def _marker_ok(value: str, expected_hex: str) -> bool:
    if value.lower() in _MARKER_OK:
        return True
    normalized = (value.lower().removeprefix("0x")
                  .replace(":", "").replace("-", "").replace("_", ""))
    return normalized == expected_hex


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
    start_idx = data.find(_START_BYTES)
    if start_idx < 0:
        return ("invalid", "missing start marker (1B 1B 1B 1B 01)")
    end_idx = data.find(_END_BYTES, start_idx + len(_START_BYTES))
    if end_idx < 0:
        return ("invalid", "missing end marker (1B 1B 1B 1B 1A)")
    payload_length = end_idx - (start_idx + len(_START_BYTES))
    if payload_length == 0:
        return ("invalid", "length 0 (no bytes between start and end markers)")
    return ("valid", ("hex", end_idx + len(_END_BYTES) - start_idx,
                      payload_length))


def _bare_fields(tokens: list[str]):
    fields = {}
    seen = set()
    for idx, token in enumerate(tokens):
        key = token.lower()
        if key in _START_LABELS or key in _END_LABELS or key in _LENGTH_LABELS:
            seen.add(key)
            fields.setdefault(
                key, tokens[idx + 1].strip(",;") if idx + 1 < len(tokens) else "")
    return fields, seen


def _parse_labeled(rest: str):
    start_m = _START_RE.search(rest)
    end_m = _END_RE.search(rest)
    length_m = _LENGTH_RE.search(rest)
    result_m = _RESULT_RE.search(rest)
    tokens = [tok.strip(",;") for tok in rest.split()]
    bare, seen = _bare_fields(tokens)
    if not (start_m or end_m or length_m or seen):
        return None
    values = {}
    for label, match in (("start", start_m), ("end", end_m),
                         ("length", length_m)):
        if match:
            values[label] = match.group(1).strip()
    for key, value in bare.items():
        label = ("start" if key in _START_LABELS
                 else "end" if key in _END_LABELS else "length")
        values.setdefault(label, value)
    missing = [label for label in ("start", "end", "length")
               if label not in values]
    if missing:
        return ("invalid", f"missing field(s): {', '.join(missing)}")
    if not _marker_ok(values["start"], _START_HEX):
        return ("invalid",
                f"bad start marker: {values['start']!r} "
                f"(expected 1B 1B 1B 1B 01)")
    if not _marker_ok(values["end"], _END_HEX):
        return ("invalid",
                f"bad end marker: {values['end']!r} "
                f"(expected 1B 1B 1B 1B 1A)")
    length = _parse_int(values["length"])
    if length is None or length < 0:
        return ("invalid", f"bad length: {values['length']!r}")
    if length == 0:
        return ("invalid", "length 0")
    if result_m and result_m.group(1).strip().lower() not in _RESULT_OK:
        return ("invalid", f"bad result: {result_m.group(1).strip()!r}")
    return ("valid", ("report", length))


def _parse_line(line: str):
    dev_m = _DEV_RE.search(line)
    if not dev_m:
        return None
    rest = line[dev_m.end():]
    labeled = _parse_labeled(rest)
    if labeled is not None:
        return labeled
    tokens = _hex_tokens(rest)
    if tokens is not None:
        return _parse_hex(tokens)
    return None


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
        print(f"FAIL: {len(invalid)} invalid frame report(s) in {source}")
        for reason in invalid:
            print(f"  {reason}")
        return 1
    if not valid:
        print(f"FAIL: no valid frame report (start marker 1B 1B 1B 1B 01, "
              f"end marker 1B 1B 1B 1B 1A, length > 0) in {source}")
        return 1
    kinds = sorted({r[0] for r in valid})
    lengths = sorted({r[1] for r in valid})
    print(f"PASS: {len(valid)} frame report(s) from {source} "
          f"(kinds: {', '.join(kinds)}, lengths: {', '.join(map(str, lengths))}, "
          f"start=1B1B1B1B01 end=1B1B1B1B1A)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="SML frame boundary check from serial output.")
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
        print(f"[dry-run] Would check SML frame boundaries (start marker "
              f"1B 1B 1B 1B 01, end marker 1B 1B 1B 1B 1A, frame length) "
              f"from {target}. No port was opened.")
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
