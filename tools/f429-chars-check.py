#!/usr/bin/env python3
"""Check STM32F429 handwritten-character GRU inference reports.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `CHARS` / `F429-CHARS` / `GRU` lines reporting a predicted
letter (single uppercase A..Z), a confidence (0..1), and optionally
the inference latency in milliseconds (latency_ms, 0..10000);
PASS when at least one plausible report is seen. Labeled forms use
letter= / predicted= / char=, confidence= / conf=, and
latency_ms= / latency= / inference_ms=. The positional form is
`F429-CHARS A 0.92 12.5` (letter, confidence, latency_ms). Exit
codes: 0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_LETTER_RE = re.compile(
    r"(?i)\b(?:letter|predicted|char)\b\s*[:=]?\s*([^\s,;]+)")
_CONF_RE = re.compile(
    r"(?i)\b(?:confidence|conf)\b\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_LATENCY_RE = re.compile(
    r"(?i)\b(?:latency_ms|latency|inference_ms)\b\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_LATENCY_LABEL_RE = re.compile(
    r"(?i)\b(?:latency_ms|latency|inference_ms)\b\s*[:=]?\s*([^\s,;]+)")
_DEV_RE = re.compile(r"(?i)\b(?:F429-CHARS|CHARS|GRU)\b")
_NUM_RE = re.compile(r"^-?\d+(?:\.\d+)?$")


def _plausible(letter: str, confidence: float,
               latency_ms: float | None) -> bool:
    if not (len(letter) == 1 and "A" <= letter <= "Z"
            and 0 <= confidence <= 1):
        return False
    return latency_ms is None or 0 <= latency_ms <= 10000


def find_reports(text: str) -> list[tuple[str, float, float | None]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device words are not
        # read as data.
        rest = line[dev_m.end():]
        letter_m = _LETTER_RE.search(rest)
        conf_m = _CONF_RE.search(rest)
        if letter_m or conf_m:
            # Labeled form: both letter and confidence are required.
            # A non-numeric confidence or latency label rejects the
            # line, and an invalid letter is never rescued below.
            if not (letter_m and conf_m):
                continue
            latency_m = _LATENCY_RE.search(rest)
            latency_label_m = _LATENCY_LABEL_RE.search(rest)
            if latency_label_m and not latency_m:
                continue
            values = (letter_m.group(1).strip(",;"),
                      float(conf_m.group(1)),
                      float(latency_m.group(1)) if latency_m else None)
            if _plausible(*values):
                reports.append(values)
            continue
        # Positional form only: standalone letter, confidence, and
        # optional latency tokens, in order. Latency is optional.
        tokens = [tok.strip(",;") for tok in rest.split()]
        if len(tokens) < 2 or "=" in tokens[0] or ":" in tokens[0]:
            continue
        if not _NUM_RE.fullmatch(tokens[1]):
            continue
        if len(tokens) >= 3 and not _NUM_RE.fullmatch(tokens[2]):
            continue
        values = (tokens[0], float(tokens[1]),
                  float(tokens[2]) if len(tokens) >= 3 else None)
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[str, float, float | None]],
           source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible handwritten-character report "
              f"(letter A..Z, confidence 0..1, latency_ms 0..10000) "
              f"in {source}")
        return 1
    letters = sorted({r[0] for r in reports})
    confidences = [r[1] for r in reports]
    latencies = [r[2] for r in reports if r[2] is not None]
    summary = (f"PASS: {len(reports)} handwritten-character report(s) "
               f"from {source} (letters: {', '.join(letters)}, "
               f"confidence: {min(confidences):.3f}..{max(confidences):.3f}")
    if latencies:
        summary += f", latency_ms: {min(latencies):.3f}..{max(latencies):.3f}"
    print(summary + ")")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="STM32F429 handwritten-character GRU check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check handwritten-character GRU reports "
              f"(letter A..Z, confidence 0..1, latency_ms 0..10000) "
              f"from {target}. No port was opened.")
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
