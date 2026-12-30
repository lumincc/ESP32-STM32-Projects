#!/usr/bin/env python3
"""Check weather-station BME280 readings and ST7735 display state.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Device tokens are WEATHER-STATION, WEATHER, BME280, ST7735, and
DISPLAY (case-insensitive, word boundaries). A reading line reports
temperature, humidity, and pressure, all three required. The labeled
form uses temp= / temperature=, hum= / humidity=, and pres= /
pressure=, with an optional unit suffix after each value (C, %, hPa,
mbar, Pa); if any labeled field is present, all three are required
and a bad value never falls back to the positional form. The
positional form, used only when no labeled field is present, is
three numeric tokens after the device token in order: temperature,
humidity, pressure. Pressure in Pa is divided by 100; hPa and mbar
are used as-is. Plausible ranges (BME280 datasheet): temperature
-40..85 C, humidity 0..100 %, pressure 300..1100 hPa. A display
state is a line with an ST7735 or DISPLAY token plus one of on, ok,
ready, updated, showing, init, or displayed, or display= / display:
followed by one of those words; a reading line may carry the display
state on the same line. PASS requires at least one plausible
complete reading and at least one display-state observation.
Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR
(bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:WEATHER-STATION|WEATHER|BME280|ST7735|DISPLAY)\b")
_TEMP_RE = re.compile(
    r"(?i)\b(?:temperature|temp)\b\s*[:=]\s*(-?\d+(?:\.\d+)?)\s*([A-Za-z%]*)(?=$|[\s,;])")
_HUM_RE = re.compile(
    r"(?i)\b(?:humidity|hum)\b\s*[:=]\s*(-?\d+(?:\.\d+)?)\s*([A-Za-z%]*)(?=$|[\s,;])")
_PRES_RE = re.compile(
    r"(?i)\b(?:pressure|pres)\b\s*[:=]\s*(-?\d+(?:\.\d+)?)\s*([A-Za-z%]*)(?=$|[\s,;])")
_LABEL_RE = re.compile(
    r"(?i)\b(?:temperature|temp|humidity|hum|pressure|pres)\b\s*[:=]")
_NUM_UNIT_RE = re.compile(r"^(-?\d+(?:\.\d+)?)([A-Za-z%]*)$")
_DISPLAY_TOKEN_RE = re.compile(r"(?i)\b(?:ST7735|DISPLAY)\b")
_STATE_WORDS = ("on", "ok", "ready", "updated", "showing", "init", "displayed")
_DISPLAY_ASSIGN_RE = re.compile(
    r"(?i)\bdisplay\b\s*[:=]\s*(" + "|".join(_STATE_WORDS) + r")\b")
_STATE_RE = re.compile(r"(?i)\b(" + "|".join(_STATE_WORDS) + r")\b")


def _plausible(temperature: float, humidity: float, pressure_hpa: float) -> bool:
    return -40 <= temperature <= 85 and 0 <= humidity <= 100 and 300 <= pressure_hpa <= 1100


def _pressure_hpa(value: float, unit: str) -> float:
    return value / 100 if unit.lower() == "pa" else value


def find_readings(text: str) -> list[tuple[float, float, float]]:
    readings = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device words are not
        # read as data.
        rest = line[dev_m.end():]
        if _LABEL_RE.search(rest):
            temp_m = _TEMP_RE.search(rest)
            hum_m = _HUM_RE.search(rest)
            pres_m = _PRES_RE.search(rest)
            if not (temp_m and hum_m and pres_m):
                continue
            temperature = float(temp_m.group(1))
            humidity = float(hum_m.group(1))
            pressure = _pressure_hpa(float(pres_m.group(1)), pres_m.group(2))
            if _plausible(temperature, humidity, pressure):
                readings.append((temperature, humidity, pressure))
            continue
        tokens = [tok.strip(",;") for tok in rest.split()]
        if len(tokens) < 3 or "=" in tokens[0] or ":" in tokens[0]:
            continue
        parsed = []
        for tok in tokens[:3]:
            m = _NUM_UNIT_RE.fullmatch(tok)
            if not m:
                parsed = None
                break
            parsed.append((float(m.group(1)), m.group(2)))
        if not parsed:
            continue
        temperature = parsed[0][0]
        humidity = parsed[1][0]
        pressure = _pressure_hpa(parsed[2][0], parsed[2][1])
        if _plausible(temperature, humidity, pressure):
            readings.append((temperature, humidity, pressure))
    return readings


def find_display_states(text: str) -> list[str]:
    states = []
    for line in text.splitlines():
        assign_m = _DISPLAY_ASSIGN_RE.search(line)
        if assign_m:
            states.append(assign_m.group(1).lower())
            continue
        if _DISPLAY_TOKEN_RE.search(line):
            state_m = _STATE_RE.search(line)
            if state_m:
                states.append(state_m.group(1).lower())
    return states


def report(readings: list[tuple[float, float, float]], display_states: list[str], source: str) -> int:
    if readings and display_states:
        temps = [r[0] for r in readings]
        hums = [r[1] for r in readings]
        pressures = [r[2] for r in readings]
        print(f"PASS: {len(readings)} weather station reading(s) from {source} "
              f"(temp: {min(temps):.2f}..{max(temps):.2f} C, "
              f"humidity: {min(hums):.2f}..{max(hums):.2f} %, "
              f"pressure: {min(pressures):.2f}..{max(pressures):.2f} hPa, "
              f"display: {len(display_states)} observation(s))")
        return 0
    missing = []
    if not readings:
        missing.append("plausible complete reading "
                       "(temp -40..85 C, humidity 0..100 %, pressure 300..1100 hPa)")
    if not display_states:
        missing.append("display state observation "
                       "(ST7735/DISPLAY on, ok, ready, updated, showing, init, or displayed)")
    print(f"FAIL: missing {' and '.join(missing)} in {source}")
    return 1


def main() -> int:
    parser = argparse.ArgumentParser(description="Weather station BME280/ST7735 check from serial output.")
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
        print(f"[dry-run] Would check weather station readings "
              f"(temp -40..85 C, humidity 0..100 %, pressure 300..1100 hPa) "
              f"and ST7735 display state from {target}. No port was opened.")
        return 0

    if args.file:
        try:
            with open(args.file, encoding="utf-8") as fh:
                text = fh.read()
        except (OSError, UnicodeDecodeError) as exc:
            print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
            return 2
        return report(find_readings(text), find_display_states(text), args.file)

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
        return report(find_readings("".join(chunks)), find_display_states("".join(chunks)), args.port)
    except (serial.SerialException, ValueError) as exc:
        print(f"ERROR: cannot use {args.port}: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
