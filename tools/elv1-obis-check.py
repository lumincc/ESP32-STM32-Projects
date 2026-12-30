#!/usr/bin/env python3
"""Check OBIS register reports from an ELV1 serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Lines are anchored on an `ELV1-OBIS` / `OBIS` token and state the
register in labeled form (`obis=` / `code=`, `name=` / `register=` /
`reg=`, `unit=`, `value=`). The OBIS code is resolved against a
known-register registry (canonical SML form `a-b:c.d.e*255`, the
same code without `*255`, or the three-group dot form, e.g.
`1.8.0`). The reported name must be a known alias for that
register, the unit must be the register's unit exactly (Wh, W, V,
or A), and the value must be numeric and inside the register's
range. A candidate line that names an unknown register, carries a
bad unit, a mismatched name, or an out-of-range value fails the
whole check even when other lines are valid. PASS when at least
one valid report is seen and no candidate line is invalid.
Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or
file error).
"""

import argparse
import math
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:ELV1-OBIS|OBIS)\b")
_OBIS_RE = re.compile(r"(?i)\b(?:obis|code)\s*[:=]\s*([^\s,;]+)")
_NAME_RE = re.compile(r"(?i)\b(?:name|register|reg)\s*[:=]\s*([^\s,;]+)")
_UNIT_RE = re.compile(r"(?i)\bunit\s*[:=]\s*([^\s,;]+)")
_VALUE_RE = re.compile(r"(?i)\bvalue\s*[:=]\s*([^\s,;]+)")

# (canonical OBIS, name aliases, unit, min, max, dot-form alias)
_REGISTERS = [
    ("1-0:1.8.0*255",
     ("energy_import", "active_energy_import", "import_energy",
      "energy_in"), "Wh", 0.0, 9999999999.0, "1.8.0"),
    ("1-0:2.8.0*255",
     ("energy_export", "active_energy_export", "export_energy",
      "energy_out"), "Wh", 0.0, 9999999999.0, "2.8.0"),
    ("1-0:1.7.0*255",
     ("power_import", "active_power_import", "import_power",
      "power_in"), "W", 0.0, 100000.0, "1.7.0"),
    ("1-0:2.7.0*255",
     ("power_export", "active_power_export", "export_power",
      "power_out"), "W", 0.0, 100000.0, "2.7.0"),
    ("1-0:32.7.0*255",
     ("voltage_l1", "l1_voltage", "voltage_phase_1", "voltage_1"),
     "V", 0.0, 300.0, "32.7.0"),
    ("1-0:52.7.0*255",
     ("voltage_l2", "l2_voltage", "voltage_phase_2", "voltage_2"),
     "V", 0.0, 300.0, "52.7.0"),
    ("1-0:72.7.0*255",
     ("voltage_l3", "l3_voltage", "voltage_phase_3", "voltage_3"),
     "V", 0.0, 300.0, "72.7.0"),
    ("1-0:31.7.0*255",
     ("current_l1", "l1_current", "current_phase_1", "current_1"),
     "A", 0.0, 200.0, "31.7.0"),
    ("1-0:51.7.0*255",
     ("current_l2", "l2_current", "current_phase_2", "current_2"),
     "A", 0.0, 200.0, "51.7.0"),
    ("1-0:71.7.0*255",
     ("current_l3", "l3_current", "current_phase_3", "current_3"),
     "A", 0.0, 200.0, "71.7.0"),
]

_BY_OBIS: dict[str, tuple] = {}
for _entry in _REGISTERS:
    _BY_OBIS[_entry[0]] = _entry
    _BY_OBIS[_entry[0].removesuffix("*255")] = _entry
    _BY_OBIS[_entry[5]] = _entry


def _parse_line(line: str):
    dev_m = _DEV_RE.search(line)
    if not dev_m:
        return None
    rest = line[dev_m.end():]
    obis_m = _OBIS_RE.search(rest)
    name_m = _NAME_RE.search(rest)
    unit_m = _UNIT_RE.search(rest)
    value_m = _VALUE_RE.search(rest)
    if not (obis_m or name_m or unit_m or value_m):
        return None
    if not (obis_m and name_m and unit_m and value_m):
        missing = [label for label, found in
                   (("obis", obis_m), ("name", name_m),
                    ("unit", unit_m), ("value", value_m)) if not found]
        return ("invalid", f"missing field(s): {', '.join(missing)}")
    entry = _BY_OBIS.get(obis_m.group(1).strip())
    if entry is None:
        return ("invalid", f"unknown register: {obis_m.group(1).strip()}")
    canonical, aliases, unit, low, high, _dot = entry
    if name_m.group(1).strip().lower() not in aliases:
        return ("invalid",
                f"name {name_m.group(1).strip()!r} does not match "
                f"{canonical} ({aliases[0]})")
    if unit_m.group(1).strip() != unit:
        return ("invalid",
                f"bad unit {unit_m.group(1).strip()!r} for "
                f"{canonical} (expected {unit})")
    try:
        value = float(value_m.group(1).strip())
    except ValueError:
        return ("invalid", f"non-numeric value: {value_m.group(1).strip()!r}")
    if not math.isfinite(value):
        return ("invalid", f"non-finite value: {value_m.group(1).strip()!r}")
    if not low <= value <= high:
        return ("invalid",
                f"value {value} out of range [{low:g}, {high:g}] "
                f"for {canonical}")
    return ("valid", (canonical, aliases[0], unit, value))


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
        print(f"FAIL: {len(invalid)} invalid OBIS report(s) in {source}")
        for reason in invalid:
            print(f"  {reason}")
        return 1
    if not valid:
        print(f"FAIL: no valid OBIS report (known register, matching "
              f"name/unit, value in range) in {source}")
        return 1
    names = sorted({r[1] for r in valid})
    print(f"PASS: {len(valid)} OBIS report(s) from {source} "
          f"(registers: {', '.join(names)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="OBIS register check from serial output.")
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
        print(f"[dry-run] Would check OBIS register reports (known "
              f"register, name/unit match, value in range) from "
              f"{target}. No port was opened.")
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
