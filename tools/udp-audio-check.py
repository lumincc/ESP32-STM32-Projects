#!/usr/bin/env python3
"""UDP audio stream check (host-side listener, no board hardware).

Default is dry-run: prints the listen command and exits.
Real mode binds a UDP socket and reports packet count / byte total
over --duration seconds; PASS when at least one packet arrives.
Exit codes: 0 = PASS (packets received), 1 = FAIL (no packets),
2 = ERROR (bad args / bind failure).
"""

import argparse
import socket
import sys
import time


def main() -> int:
    parser = argparse.ArgumentParser(description="UDP audio stream listener check.")
    parser.add_argument("--port", type=int, default=5000, help="UDP listen port")
    parser.add_argument("--duration", type=float, default=5.0, help="Seconds to listen")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not bind a socket")
    args = parser.parse_args()

    if args.dry_run:
        print(f"[dry-run] Would listen on UDP port {args.port} for {args.duration}s and report packet count / bytes. No socket was bound.")
        return 0

    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind(("0.0.0.0", args.port))
            sock.settimeout(0.5)
            deadline = time.time() + args.duration
            packets = 0
            total_bytes = 0
            while time.time() < deadline:
                try:
                    data, _addr = sock.recvfrom(4096)
                    packets += 1
                    total_bytes += len(data)
                except socket.timeout:
                    pass
    except OSError as exc:
        print(f"ERROR: cannot bind UDP port {args.port}: {exc}", file=sys.stderr)
        return 2

    if packets == 0:
        print(f"FAIL: no UDP packets on port {args.port} within {args.duration}s")
        return 1
    print(f"PASS: {packets} UDP packet(s), {total_bytes} byte(s) on port {args.port}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
