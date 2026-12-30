#!/usr/bin/env python3
"""Check MTCNN core cascade reports from serial.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Device tokens are MTCNN-CORE and MTCNN (case-insensitive, word
boundaries). A report line gives a cascade stage, a frame width and
height, a candidate count, and the candidate boxes. The labeled form
uses stage= / stage:, width= / frame_width=, height= /
frame_height=, and count= / candidates=, with boxes as repeated
box=x,y,w,h and/or boxes=x,y,w,h;x,y,w,h (semicolon separated). If
any labeled field is present, all of stage, width, height, and count
are required and a bad value never falls back to the positional
form. The positional form, used only when no labeled field is
present, is `MTCNN-CORE P-Net 320 240 2 10,20,50,40 100,80,60,60`
(stage, width, height, count, then exactly count x,y,w,h tuples).
Known stages are p-net, r-net, and o-net (also pnet, rnet, and
onnet), case-insensitive. Valid when width > 0, height > 0, count
is an integer >= 0, the parsed box count equals count exactly
(count 0 means no boxes), and every box has x >= 0, y >= 0, w > 0,
h > 0, x + w <= width, and y + h <= height. PASS when at least one
valid report is seen. Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR
(bad args / port or file error).
"""

import argparse
import re
import sys
import time

_DEV_RE = re.compile(r"(?i)\b(?:MTCNN-CORE|MTCNN)\b")
_STAGE_RE = re.compile(r"(?i)\bstage\b\s*[:=]\s*([^\s,;]+)")
_WIDTH_RE = re.compile(r"(?i)\b(?:frame_width|width)\b\s*[:=]\s*([^\s,;]+)")
_HEIGHT_RE = re.compile(r"(?i)\b(?:frame_height|height)\b\s*[:=]\s*([^\s,;]+)")
_COUNT_RE = re.compile(r"(?i)\b(?:candidates|count)\b\s*[:=]\s*([^\s,;]+)")
_BOX_RE = re.compile(r"(?i)\b(?:boxes|box)\b\s*[:=]\s*([^\s]+)")
_LABEL_RE = re.compile(
    r"(?i)\b(?:stage|frame_width|width|frame_height|height|candidates|count|boxes|box)\b\s*[:=]")
_INT_RE = re.compile(r"^-?\d+$")
_STAGES = {"p-net", "r-net", "o-net"}
_STAGE_ALIASES = {
    "p-net": "p-net",
    "pnet": "p-net",
    "r-net": "r-net",
    "rnet": "r-net",
    "o-net": "o-net",
    "onnet": "o-net",
}


def _normalize_stage(value: str) -> str | None:
    return _STAGE_ALIASES.get(value.lower())


def _plausible(stage: str, width: int, height: int, count: int,
               boxes: tuple[tuple[int, int, int, int], ...]) -> bool:
    return (
        stage in _STAGES
        and width > 0
        and height > 0
        and count >= 0
        and len(boxes) == count
        and all(
            x >= 0 and y >= 0 and w > 0 and h > 0
            and x + w <= width and y + h <= height
            for x, y, w, h in boxes
        )
    )


def _parse_int(value: str) -> int | None:
    if not _INT_RE.fullmatch(value):
        return None
    return int(value)


def _parse_box(value: str) -> tuple[int, int, int, int] | None:
    parts = value.split(",")
    if len(parts) != 4:
        return None
    values = []
    for part in parts:
        value = _parse_int(part)
        if value is None:
            return None
        values.append(value)
    return tuple(values)


def find_reports(text: str) -> list[tuple[str, int, int, int, tuple[tuple[int, int, int, int], ...]]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device words are not
        # read as data.
        rest = line[dev_m.end():]
        if _LABEL_RE.search(rest):
            # Labeled form: stage, width, height, and count are all
            # required. A bad value is never rescued by the
            # positional form below.
            stage_m = _STAGE_RE.search(rest)
            width_m = _WIDTH_RE.search(rest)
            height_m = _HEIGHT_RE.search(rest)
            count_m = _COUNT_RE.search(rest)
            if not (stage_m and width_m and height_m and count_m):
                continue
            stage = _normalize_stage(stage_m.group(1))
            width = _parse_int(width_m.group(1))
            height = _parse_int(height_m.group(1))
            count = _parse_int(count_m.group(1))
            if stage is None or width is None or height is None or count is None:
                continue
            boxes = []
            for box_m in _BOX_RE.finditer(rest):
                for part in box_m.group(1).split(";"):
                    box = _parse_box(part)
                    if box is None:
                        boxes = None
                        break
                    boxes.append(box)
                if boxes is None:
                    break
            if boxes is None:
                continue
            if _plausible(stage, width, height, count, tuple(boxes)):
                reports.append((stage, width, height, count, tuple(boxes)))
            continue
        # Positional form only: stage, width, height, count, then
        # exactly count x,y,w,h tuples, in order.
        tokens = rest.split()
        if len(tokens) < 4 or "=" in tokens[0] or ":" in tokens[0]:
            continue
        stage = _normalize_stage(tokens[0])
        width = _parse_int(tokens[1])
        height = _parse_int(tokens[2])
        count = _parse_int(tokens[3])
        if stage is None or width is None or height is None or count is None:
            continue
        if len(tokens) != 4 + count:
            continue
        boxes = []
        for tok in tokens[4:]:
            box = _parse_box(tok)
            if box is None:
                boxes = None
                break
            boxes.append(box)
        if boxes is None:
            continue
        if _plausible(stage, width, height, count, tuple(boxes)):
            reports.append((stage, width, height, count, tuple(boxes)))
    return reports


def report(reports: list[tuple[str, int, int, int, tuple[tuple[int, int, int, int], ...]]], source: str) -> int:
    if not reports:
        print(f"FAIL: no valid MTCNN report "
              f"(stage p-net/r-net/o-net, width > 0, height > 0, "
              f"count >= 0, boxes within frame) in {source}")
        return 1
    stages = sorted({r[0] for r in reports})
    widths = [r[1] for r in reports]
    heights = [r[2] for r in reports]
    counts = [r[3] for r in reports]
    box_total = sum(len(r[4]) for r in reports)
    print(f"PASS: {len(reports)} MTCNN report(s) from {source} "
          f"(stages: {', '.join(stages)}, "
          f"width: {min(widths)}..{max(widths)}, "
          f"height: {min(heights)}..{max(heights)}, "
          f"count: {min(counts)}..{max(counts)}, "
          f"boxes: {box_total})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="MTCNN core cascade check from serial output.")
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
        print(f"[dry-run] Would check MTCNN reports "
              f"(stage p-net/r-net/o-net, width > 0, height > 0, "
              f"count >= 0, boxes within frame) "
              f"from {target}. No port was opened.")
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
