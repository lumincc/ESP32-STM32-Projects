#!/usr/bin/env python3
"""Check SML telegram peak reports from an ELV1 serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Lines are anchored on an `ELV1-PEAK` / `PEAK` token. A report states
the peak OBIS value, the timestamp at which that peak occurred, and
the OBIS code, in `peak=` / `timestamp=` / `obis=` form (aliases:
`peak_value=` / `value=`, `ts=` / `time=` / `uptime=` / `elapsed=` /
`timestamp_us=` / `timestamp_ms=`, `code=`) or as bare fields
(`peak 400 timestamp 1700000000 obis 1.8.0`). The peak must be a
finite number >= 0, the timestamp a finite number in
[0, 9223372036854775807] (the signed 64-bit range used for
monotonic / epoch timestamps), and the OBIS must be the SML
six-group form `a-b:c.d.e*f` (each group 0..255) or the 3..6 group
dot form. A candidate line with a missing field, a bad number, a
negative peak, a timestamp out of range, or a bad OBIS fails the
whole check. PASS when at least one valid report is seen and no
candidate line is invalid. Exit codes: 0 = PASS, 1 = FAIL,
2 = ERROR (bad args / port or file error).
"""

import argparse
import math
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:ELV1-PEAK|PEAK)\b")
_PEAK_LABELS = ("peak_value", "peak", "value")
_TIMESTAMP_LABELS = ("timestamp_us", "timestamp_ms", "timestamp",
                     "ts", "time", "uptime", "elapsed")
_OBIS_LABELS = ("obis", "code")
_LABELS = {
    "peak": _PEAK_LABELS,
    "timestamp": _TIMESTAMP_LABELS,
    "obis": _OBIS_LABELS,
}
_REQUIRED = ("peak", "timestamp", "obis")
_FIELD_RE = {
    field: re.compile(
        r"(?i)\b(?:" + "|".join(labels) + r")\s*[:=]\s*([^\s,;]+)")
    for field, labels in _LABELS.items()
}
_BARE_LABELS = {label: field
                for field, labels in _LABELS.items() for label in labels}
_SML_OBIS_RE = re.compile(
    r"(\d{1,3})-(\d{1,3}):(\d{1,3})\.(\d{1,3})\.(\d{1,3})\*(\d{1,3})")
_DOT_OBIS_RE = re.compile(r"(?:\d{1,3}\.){2,5}\d{1,3}(?:\([^)]+\))?")
_MAX_TIMESTAMP = 9223372036854775807


def _valid_obis(value: str) -> bool:
    value = value.strip()
    match = _SML_OBIS_RE.fullmatch(value)
    if match:
        return all(int(group) <= 255 for group in match.groups())
    if not _DOT_OBIS_RE.fullmatch(value):
        return False
    core = re.split(r"\(", value, maxsplit=1)[0]
    groups = core.split(".")
    return 3 <= len(groups) <= 6 and all(
        group.isdigit() and int(group) <= 255 for group in groups)


def _parse_float(value: str, suffixes: tuple[str, ...] = ()) -> float | None:
    text = value.strip()
    for suffix in suffixes:
        if text.lower().endswith(suffix):
            text = text[: -len(suffix)]
            break
    try:
        number = float(text)
    except ValueError:
        return None
    return number if math.isfinite(number) else None


def _bare_fields(tokens: list[str]) -> dict[str, str]:
    fields = {}
    for idx, token in enumerate(tokens):
        field = _BARE_LABELS.get(token.lower())
        if field and field not in fields and idx + 1 < len(tokens):
            fields[field] = tokens[idx + 1].strip(",;")
    return fields


def _parse_line(line: str):
    dev_m = _DEV_RE.search(line)
    if not dev_m:
        return None
    rest = line[dev_m.start():]
    values = {}
    for field, pattern in _FIELD_RE.items():
        match = pattern.search(rest)
        if match:
            values[field] = match.group(1).strip()
    if not values:
        values = _bare_fields([tok.strip(",;") for tok in rest.split()])
    if not values:
        return None
    missing = [field for field in _REQUIRED if field not in values]
    if missing:
        return ("invalid", f"missing field(s): {', '.join(missing)}")
    peak = _parse_float(values["peak"])
    if peak is None:
        return ("invalid", f"bad peak: {values['peak']!r}")
    if peak < 0:
        return ("invalid", f"negative peak: {peak}")
    timestamp = _parse_float(values["timestamp"],
                             ("us", "µs", "ms", "s"))
    if timestamp is None:
        return ("invalid", f"bad timestamp: {values['timestamp']!r}")
    if not 0 <= timestamp <= _MAX_TIMESTAMP:
        return ("invalid",
                f"timestamp {timestamp} out of range "
                f"[0, {_MAX_TIMESTAMP}]")
    if not _valid_obis(values["obis"]):
        return ("invalid", f"bad OBIS: {values['obis']!r}")
    return ("valid", ("peak", peak, timestamp, values["obis"].strip()))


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
        print(f"FAIL: {len(invalid)} invalid peak report(s) in {source}")
        for reason in invalid:
            print(f"  {reason}")
        return 1
    if not valid:
        print(f"FAIL: no valid peak report (peak >= 0, timestamp in "
              f"[0, {_MAX_TIMESTAMP}], valid OBIS) in {source}")
        return 1
    print(f"PASS: {len(valid)} peak report(s) from {source} "
          f"(peaks: {', '.join(str(r[1]) for r in valid)}, "
          f"timestamps: {', '.join(str(r[2]) for r in valid)}, "
          f"OBIS: {', '.join(sorted({r[3] for r in valid}))})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="SML telegram peak check from serial output.")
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
        print(f"[dry-run] Would check SML telegram peak reports "
              f"(peak >= 0, timestamp in [0, {_MAX_TIMESTAMP}], "
              f"valid OBIS) from {target}. "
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
    if args.duration <= 0:
        print(f"ERROR: invalid duration {args.duration}", file=sys.stderr)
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
