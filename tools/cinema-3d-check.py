#!/usr/bin/env python3
"""Check ESP32 cinema-3d rendering reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `CINEMA-3D` / `ILI9341` / `RENDER` lines reporting the frame
rate (fps, 0..120), the output resolution (width x height, 1..4096),
and optionally the frame time in milliseconds (frame_ms, 0..1000) for
real-time 3D landscape rendering on the ILI9341 320x240 display with
dual-core band rendering and scanline output; PASS when at least one
plausible report is seen. Exit codes:
0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or file error).
"""

import argparse
import re
import sys
import time

_FPS_RE = re.compile(r"(?i)\bfps\b\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_RES_RE = re.compile(r"(?i)\b(?:resolution|res)\b\s*[:=]?\s*(-?\d+)\s*x\s*(-?\d+)")
_FRAME_RE = re.compile(r"(?i)\b(?:frame_ms|frame)\b\s*[:=]?\s*(-?\d+(?:\.\d+)?)")
_DEV_RE = re.compile(r"(?i)\b(?:CINEMA-3D|ILI9341|RENDER)\b")


def _plausible(fps: float, width: int, height: int,
               frame_ms: float | None) -> bool:
    if not (0 <= fps <= 120 and 1 <= width <= 4096 and 1 <= height <= 4096):
        return False
    return frame_ms is None or 0 <= frame_ms <= 1000


def find_reports(text: str) -> list[tuple[float, int, int, float | None]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device digits such as the
        # 9341 in ILI9341 are not read as data.
        rest = line[dev_m.end():]
        fps_m = _FPS_RE.search(rest)
        res_m = _RES_RE.search(rest)
        frame_m = _FRAME_RE.search(rest)
        if fps_m and res_m:
            values = (float(fps_m.group(1)), int(res_m.group(1)),
                      int(res_m.group(2)),
                      float(frame_m.group(1)) if frame_m else None)
            if _plausible(*values):
                reports.append(values)
            continue
        # Positional form only: standalone numeric tokens. This keeps
        # glued values such as fps=60 or 320x240 out of the values.
        nums = [tok.strip(",;") for tok in rest.split()
                if re.fullmatch(r"-?\d+(?:\.\d+)?", tok.strip(",;"))]
        if len(nums) < 3 or "." in nums[1] or "." in nums[2]:
            continue
        values = (float(nums[0]), int(nums[1]), int(nums[2]),
                  float(nums[3]) if len(nums) >= 4 else None)
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[float, int, int, float | None]],
           source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible cinema-3d report (fps 0..120, "
              f"resolution 1..4096x1..4096, frame_ms 0..1000) in {source}")
        return 1
    fpses = [r[0] for r in reports]
    widths = [r[1] for r in reports]
    heights = [r[2] for r in reports]
    frames = [r[3] for r in reports if r[3] is not None]
    summary = (f"PASS: {len(reports)} cinema-3d report(s) from {source} "
               f"(fps: {min(fpses):.1f}..{max(fpses):.1f}, "
               f"resolution: {min(widths)}x{min(heights)}.."
               f"{max(widths)}x{max(heights)}")
    if frames:
        summary += f", frame_ms: {min(frames):.3f}..{max(frames):.3f}"
    print(summary + ")")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Cinema-3D rendering check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check cinema-3d rendering reports (fps 0..120, "
              f"resolution 1..4096x1..4096, frame_ms 0..1000) from {target}. No port was opened.")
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
