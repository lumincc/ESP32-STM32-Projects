#!/usr/bin/env python3
"""Check SML telegram rolling-average reports from an ELV1 serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Lines are anchored on an `ELV1-AVG` / `AVG` token. A report states
the sliding-window length, the sample count inside it, and the
rolling mean of the OBIS values over that window, in `window=` /
`count=` / `mean=` form (aliases: `window_s=` / `window_sec=` /
`window_seconds=`, `sample_count=` / `samples=` / `telegrams=` /
`total=`, `avg=` / `average=`) or as bare fields (`window 60 count
3 mean 200`). Optional fields `min=` / `max=` (aliases
`minimum=` / `min_value=`, `maximum=` / `max_value=`) bound the
mean, `sum=` (`total_sum=` / `sum_value=`) must agree with
mean * count, and `obis=` / `code=` names the register.
The window must be greater than 0, the count a non-negative
integer, and the mean a finite number. With count 0 the mean and
any sum must be 0. A present min / max must bracket the mean
(min not exceeding max), and a present sum must satisfy
mean == sum / count. A candidate line with a missing required
field, a bad number, a window of 0, a negative count, or a mean
out of range fails the whole check. PASS when at least one valid
report is seen and no candidate line is invalid.
Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or
file error).
"""

import argparse
import math
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:ELV1-AVG|AVG)\b")
_WINDOW_LABELS = ("window_seconds", "window_secs", "window_sec",
                  "window_s", "window")
_COUNT_LABELS = ("sample_count", "samples_count", "telegram_count",
                 "received_count", "total_count", "telegrams",
                 "telegram", "total", "samples", "sample", "count", "n")
_MEAN_LABELS = ("average", "avg_value", "mean_value", "mean", "avg")
_MIN_LABELS = ("minimum", "min_value", "lo", "min")
_MAX_LABELS = ("maximum", "max_value", "hi", "max")
_SUM_LABELS = ("total_sum", "sum_value", "sum")
_OBIS_LABELS = ("obis", "code")
_LABELS = {
    "window": _WINDOW_LABELS,
    "count": _COUNT_LABELS,
    "mean": _MEAN_LABELS,
    "min": _MIN_LABELS,
    "max": _MAX_LABELS,
    "sum": _SUM_LABELS,
    "obis": _OBIS_LABELS,
}
_REQUIRED = ("window", "count", "mean")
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
    missing = [field for field in _REQUIRED if field not in values]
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
    mean = _parse_float(values["mean"])
    if mean is None:
        return ("invalid", f"bad mean: {values['mean']!r}")
    if count == 0 and mean != 0:
        return ("invalid", f"mean {mean} out of range for count 0")
    bounds = {}
    for field in ("min", "max", "sum"):
        if field in values:
            number = _parse_float(values[field])
            if number is None:
                return ("invalid", f"bad {field}: {values[field]!r}")
            bounds[field] = number
    if "min" in bounds and "max" in bounds and bounds["min"] > bounds["max"]:
        return ("invalid",
                f"min {bounds['min']} > max {bounds['max']}")
    if "min" in bounds:
        tolerance = max(1e-9, 1e-6 * max(1.0, abs(bounds["min"])))
        if mean < bounds["min"] - tolerance:
            return ("invalid",
                    f"mean {mean} out of range: below min {bounds['min']}")
    if "max" in bounds:
        tolerance = max(1e-9, 1e-6 * max(1.0, abs(bounds["max"])))
        if mean > bounds["max"] + tolerance:
            return ("invalid",
                    f"mean {mean} out of range: above max {bounds['max']}")
    if "sum" in bounds:
        if count == 0:
            if bounds["sum"] != 0:
                return ("invalid",
                        f"sum {bounds['sum']} out of range for count 0")
        else:
            expected = bounds["sum"] / count
            tolerance = max(1e-9, 1e-6 * max(1.0, abs(expected)))
            if abs(mean - expected) > tolerance:
                return ("invalid",
                        f"mean {mean} out of range: != sum/count "
                        f"{expected:.4f} (sum {bounds['sum']}, "
                        f"count {count})")
    obis = values.get("obis", "").strip() or None
    if obis is not None and not _valid_obis(obis):
        return ("invalid", f"bad OBIS: {obis!r}")
    return ("valid", ("report", window, count, mean,
                      bounds.get("min"), bounds.get("max"),
                      bounds.get("sum"), obis))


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
        print(f"FAIL: {len(invalid)} invalid average report(s) in {source}")
        for reason in invalid:
            print(f"  {reason}")
        return 1
    if not valid:
        print(f"FAIL: no valid average report (window > 0, count >= 0, "
              f"mean in [min, max] and == sum/count) in {source}")
        return 1
    print(f"PASS: {len(valid)} average report(s) from {source} "
          f"(windows: {', '.join(str(r[1]) for r in valid)}, "
          f"counts: {', '.join(str(r[2]) for r in valid)}, "
          f"means: {', '.join(str(r[3]) for r in valid)}, "
          f"OBIS: {', '.join(sorted({r[7] for r in valid if r[7]})) or 'none'})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="SML telegram rolling-average check from serial output.")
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
        print(f"[dry-run] Would check SML telegram rolling-average "
              f"reports (window > 0, count >= 0, mean in [min, max] "
              f"and == sum/count) from {target}. "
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
