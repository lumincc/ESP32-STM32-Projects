#!/usr/bin/env python3
"""Compare a VEML6040 RGBW reading from a serial log against reference values.

Default is dry-run: prints what would be compared. --file parses an
offline log for lines like `RGBW R=.. G=.. B=.. W=..` (last one wins).
Without --ref-* flags, reporting a reading is PASS. With reference
flags, each channel must be within --tolerance percent of the reference.
Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR (bad args / file error).
"""

import argparse
import re
import sys


def find_reading(text: str) -> dict[str, int] | None:
    pattern = re.compile(r"(?i)\bRGBW\b.*R\s*=\s*(\d+).*G\s*=\s*(\d+).*B\s*=\s*(\d+).*W\s*=\s*(\d+)")
    matches = pattern.findall(text)
    if not matches:
        return None
    r, g, b, w = matches[-1]
    return {"R": int(r), "G": int(g), "B": int(b), "W": int(w)}


def main() -> int:
    parser = argparse.ArgumentParser(description="RGBW reading comparison against reference values.")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--ref-r", type=int, help="Reference R value")
    parser.add_argument("--ref-g", type=int, help="Reference G value")
    parser.add_argument("--ref-b", type=int, help="Reference B value")
    parser.add_argument("--ref-w", type=int, help="Reference W value")
    parser.add_argument("--tolerance", type=float, default=10.0, help="Allowed relative error in percent")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not read any file")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would parse last RGBW reading from {args.file or '(no file)'}"
              f" and compare within {args.tolerance}% of reference. No file was read.")
        return 0

    if not args.file:
        print("ERROR: --file is required (or use --dry-run)", file=sys.stderr)
        return 2

    try:
        with open(args.file, encoding="utf-8") as fh:
            text = fh.read()
    except OSError as exc:
        print(f"ERROR: cannot read {args.file}: {exc}", file=sys.stderr)
        return 2

    reading = find_reading(text)
    if reading is None:
        print(f"FAIL: no RGBW reading in {args.file}")
        return 1

    refs = {"R": args.ref_r, "G": args.ref_g, "B": args.ref_b, "W": args.ref_w}
    if all(v is None for v in refs.values()):
        print(f"PASS: RGBW reading R={reading['R']} G={reading['G']} B={reading['B']} W={reading['W']}")
        return 0

    bad = []
    for key, ref in refs.items():
        if ref is None:
            continue
        if ref == 0:
            if reading[key] != 0:
                bad.append(f"{key}: {reading[key]} vs ref 0")
        elif abs(reading[key] - ref) / ref * 100 > args.tolerance:
            bad.append(f"{key}: {reading[key]} vs ref {ref} (>{args.tolerance}%)")
    if bad:
        print("FAIL: " + "; ".join(bad))
        return 1
    print(f"PASS: RGBW within {args.tolerance}% of reference: " +
          ", ".join(f"{k}={reading[k]}" for k in ("R", "G", "B", "W")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
