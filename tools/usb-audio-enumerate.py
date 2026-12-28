#!/usr/bin/env python3
"""Enumerate USB audio (UAC) devices from /sys/bus/usb/devices.

Default is dry-run: prints what would be scanned. Real mode lists
interfaces whose bInterfaceClass is 01 (Audio) with vendor/product.
Exit codes: 0 = enumeration completed, 1 = FAIL (--require and no
audio device), 2 = ERROR (sysfs not available).
"""

import argparse
import os
import sys


def read_file(path: str) -> str:
    try:
        with open(path, encoding="utf-8") as fh:
            return fh.read().strip()
    except OSError:
        return ""


def enumerate_audio() -> list[tuple[str, str, str, str]]:
    root = "/sys/bus/usb/devices"
    found = []
    for name in sorted(os.listdir(root)):
        path = os.path.join(root, name)
        if read_file(os.path.join(path, "bInterfaceClass")) != "01":
            continue
        found.append((
            name,
            read_file(os.path.join(path, "idVendor")),
            read_file(os.path.join(path, "idProduct")),
            read_file(os.path.join(path, "product")) or read_file(os.path.join(path, "manufacturer")),
        ))
    return found


def main() -> int:
    parser = argparse.ArgumentParser(description="USB audio (UAC) device enumeration via sysfs.")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not scan sysfs")
    parser.add_argument("--require", action="store_true", help="Exit 1 when no audio device is found")
    args = parser.parse_args()

    if args.dry_run:
        print("[dry-run] Would scan /sys/bus/usb/devices for bInterfaceClass 01 (Audio) and print vendor/product.")
        print("[dry-run] No scan was performed.")
        return 0

    if not os.path.isdir("/sys/bus/usb/devices"):
        print("ERROR: /sys/bus/usb/devices not available", file=sys.stderr)
        return 2

    devices = enumerate_audio()
    print(f"Audio devices found: {len(devices)}")
    for name, vendor, product, label in devices:
        print(f"  {name}: vendor={vendor} product={product} {label}".rstrip())
    if not devices:
        print("(no audio devices)")
        return 1 if args.require else 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
