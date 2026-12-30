#!/usr/bin/env python3
"""Check SML telegram rate-limiter reports from an ELV1 serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Lines are anchored on an `ELV1-RATE` / `RATE` token. A report states
the sliding-window length, the telegram count inside it, the arrival
rate, and the dropped count, in `window=` / `count=` / `rate=` /
`dropped=` form (aliases: `window_s=` / `window_sec=` /
`window_seconds=`, `telegram_count=` / `telegrams=` / `total=`,
`rate_per_s=` / `telegrams_per_s=` / `tps=`, `drops=` /
`dropped_count=` / `drop=`) or as bare fields (`window 10 count 42
rate 4.2 dropped 3`). The window must be greater than 0, the count
and the dropped count must be non-negative integers, and the rate
must be non-negative and consistent with count / window (within
1% relative, 0.01 absolute). A candidate line with a missing field,
a bad number, a window of 0, a negative count, or a rate out of
range fails the whole check. PASS when at least one valid report is
seen and no candidate line is invalid. Exit codes: 0 = PASS,
1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:ELV1-RATE|RATE)\b")
_WINDOW_LABELS = ("window_seconds", "window_secs", "window_sec",
                  "window_s", "window")
_COUNT_LABELS = ("telegram_count", "received_count", "total_count",
                 "telegrams", "telegram", "total", "count", "n")
_RATE_LABELS = ("telegrams_per_s", "rate_per_sec", "rate_per_s",
                "telegram_rate", "t_per_s", "tps", "rate")
_DROPPED_LABELS = ("dropped_count", "drop_count", "dropped",
                   "drops", "drop")
_LABELS = {
    "window": _WINDOW_LABELS,
    "count": _COUNT_LABELS,
    "rate": _RATE_LABELS,
    "dropped": _DROPPED_LABELS,
}
_FIELD_RE = {
    field: re.compile(
        r"(?i)\b(?:" + "|".join(labels) + r")\s*[:=]\s*([^\s,;]+)")
    for field, labels in _LABELS.items()
}
_BARE_LABELS = {label: field
                for field, labels in _LABELS.items() for label in labels}


def _parse_int(value: str) -> int | None:
    text = value.strip()
    try:
        if text.lower().startswith("0x"):
            return int(text, 16)
        return int(text, 10)
    except ValueError:
        return None


def _parse_float(value: str, suffixes: tuple[str, ...] = ()) -> float | None:
    text = value.strip()
    for suffix in suffixes:
        if text.lower().endswith(suffix):
            text = text[: -len(suffix)]
            break
    try:
        return float(text)
    except ValueError:
        return None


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
    rest = line[dev_m.end():]
    values = {}
    for field, pattern in _FIELD_RE.items():
        match = pattern.search(rest)
        if match:
            values[field] = match.group(1).strip()
    if not values:
        values = _bare_fields([tok.strip(",;") for tok in rest.split()])
    if not values:
        return None
    missing = [field for field in _LABELS if field not in values]
    if missing:
        return ("invalid", f"missing field(s): {', '.join(missing)}")
    window = _parse_float(values["window"], ("s",))
    if window is None:
        return ("invalid", f"bad window: {values['window']!r}")
    if window <= 0:
        return ("invalid", f"window {window} <= 0")
    count = _parse_int(values["count"])
    if count is None:
        return ("invalid", f"bad count: {values['count']!r}")
    if count < 0:
        return ("invalid", f"negative count: {count}")
    rate = _parse_float(values["rate"], ("/s",))
    if rate is None:
        return ("invalid", f"bad rate: {values['rate']!r}")
    if rate < 0:
        return ("invalid", f"negative rate: {rate}")
    dropped = _parse_int(values["dropped"])
    if dropped is None:
        return ("invalid", f"bad dropped: {values['dropped']!r}")
    if dropped < 0:
        return ("invalid", f"negative dropped: {dropped}")
    expected = count / window
    tolerance = max(0.01, abs(expected) * 0.01)
    if abs(rate - expected) > tolerance:
        return ("invalid",
                f"rate out of range: rate {rate} != count/window "
                f"{expected:.4f} (count {count}, window {window})")
    return ("valid", ("report", window, count, rate, dropped))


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
        print(f"FAIL: {len(invalid)} invalid rate report(s) in {source}")
        for reason in invalid:
            print(f"  {reason}")
        return 1
    if not valid:
        print(f"FAIL: no valid rate report (window > 0, count >= 0, "
              f"rate == count/window, dropped >= 0) in {source}")
        return 1
    print(f"PASS: {len(valid)} rate report(s) from {source} "
          f"(windows: {', '.join(str(r[1]) for r in valid)}, "
          f"counts: {', '.join(str(r[2]) for r in valid)}, "
          f"rates: {', '.join(str(r[3]) for r in valid)}, "
          f"dropped: {', '.join(str(r[4]) for r in valid)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="SML telegram rate-limiter check from serial output.")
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
        print(f"[dry-run] Would check SML telegram rate reports (window, "
              f"telegram count, rate, dropped) from {target}. "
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
