#!/usr/bin/env python3
"""Check ESP32 wifi-nat-dns reports from a serial log.

Default is dry-run: prints what would be checked and exits.
--file parses an offline log; --port reads a serial port for --duration.
Looks for `WIFI-NAT-DNS` / `NAT-DNS` / `DNS-RELAY` / `AP-NAT` lines
reporting an AP subnet (CIDR), NAT state, and a DNS upstream with a
port for the ESP32 STA/AP gateway: STA joins an upstream 2.4 GHz
network, AP serves a local subnet, NAT forwards AP-side traffic, and
DNS relay forwards queries to the upstream resolver (no Tailscale
userspace). Labeled forms use subnet= / ap_subnet= / network=,
nat=, dns_upstream= / upstream= / dns=, and dns_port= / port=.
The positional form is `WIFI-NAT-DNS 192.168.4.0/24 nat on 8.8.8.8 53`.
Plausible when the subnet is a valid CIDR (four octets 0..255, prefix
0..32), NAT is enabled (on/forward/enabled/true), a DNS upstream
IPv4 (octets 0..255) is present, and the port (default 53 when
omitted) is in 1..65535; PASS when at least one plausible report is
seen. Exit codes: 0 = PASS, 1 = FAIL, 2 = ERROR (bad args / port or
file error).
"""

import argparse
import re
import sys
import time

_SUBNET_RE = re.compile(
    r"(?i)\b(?:ap_subnet|ap-subnet|subnet|network)\s*[:=]\s*([^\s,;]+)")
_NAT_RE = re.compile(r"(?i)\bnat\b\s*[:=]\s*([^\s,;]+)")
_DNS_RE = re.compile(
    r"(?i)\b(?:dns_upstream|dns-upstream|upstream|dns)\b\s*[:=]\s*([^\s,;]+)")
_PORT_RE = re.compile(
    r"(?i)\b(?:dns_port|dns-port|port)\b\s*[:=]\s*([^\s,;]+)")
_DEV_RE = re.compile(r"(?i)\b(?:WIFI-NAT-DNS|NAT-DNS|DNS-RELAY|AP-NAT)\b")
_IP_SHAPE_RE = re.compile(r"^\d+\.\d+\.\d+\.\d+$")
_INT_RE = re.compile(r"^-?\d+$")
_KEY_VALUE_RE = re.compile(
    r"(?i)^(ap_subnet|ap-subnet|subnet|network|dns_upstream|dns-upstream"
    r"|dns_port|dns-port|upstream|dns|nat|port)[:=](.+)$")
_BARE_KEYS = {
    "ap_subnet": "subnet", "ap-subnet": "subnet", "subnet": "subnet",
    "network": "subnet", "nat": "nat",
    "dns_upstream": "dns_upstream", "dns-upstream": "dns_upstream",
    "upstream": "dns_upstream", "dns": "dns_upstream",
    "dns_port": "dns_port", "dns-port": "dns_port", "port": "dns_port",
}
_NAT_ON = {"on", "forward", "enabled", "true"}
_NAT_VALUES = {"on", "off", "forward", "enabled", "true", "false", "disabled"}


def _valid_ipv4(value: str) -> bool:
    parts = value.split(".")
    if len(parts) != 4:
        return False
    for part in parts:
        if not part.isdigit() or not 0 <= int(part) <= 255:
            return False
    return True


def _valid_cidr(value: str) -> bool:
    if value.count("/") != 1:
        return False
    ip, prefix = value.split("/")
    if not prefix.isdigit() or not 0 <= int(prefix) <= 32:
        return False
    return _valid_ipv4(ip)


def _parse_port(raw: str | None) -> int | None:
    if raw is None:
        return 53
    if not _INT_RE.fullmatch(raw):
        return None
    return int(raw)


def _plausible(subnet: str | None, nat: bool, dns_upstream: str | None,
               dns_port: int | None) -> bool:
    return (subnet is not None and _valid_cidr(subnet) and nat
            and dns_upstream is not None and _valid_ipv4(dns_upstream)
            and dns_port is not None and 1 <= dns_port <= 65535)


def _split_dns_port(value: str, port_raw: str | None) -> tuple[str, str | None]:
    if port_raw is not None or ":" not in value:
        return value, port_raw
    ip, _, port = value.partition(":")
    return ip, port


def _labeled_values(rest: str):
    subnet_m = _SUBNET_RE.search(rest)
    nat_m = _NAT_RE.search(rest)
    dns_m = _DNS_RE.search(rest)
    port_m = _PORT_RE.search(rest)
    if not (subnet_m and nat_m and dns_m):
        return None
    dns_value, port_raw = _split_dns_port(
        dns_m.group(1).strip(), port_m.group(1).strip() if port_m else None)
    return (subnet_m.group(1).strip(), nat_m.group(1).strip().lower() in _NAT_ON,
            dns_value, _parse_port(port_raw))


def _token_values(rest: str):
    subnet = None
    nat_raw = None
    dns_upstream = None
    port_raw = None
    tokens = [tok.strip(",;") for tok in rest.split()]
    i = 0
    while i < len(tokens):
        tok = tokens[i]
        kv_m = _KEY_VALUE_RE.match(tok)
        if kv_m:
            field = _BARE_KEYS[kv_m.group(1).lower()]
            value = kv_m.group(2).strip()
            if field == "subnet" and subnet is None:
                subnet = value
            elif field == "nat" and nat_raw is None:
                nat_raw = value.lower()
            elif field == "dns_upstream" and dns_upstream is None:
                dns_upstream = value
            elif field == "dns_port" and port_raw is None:
                port_raw = value
            i += 1
            continue
        field = _BARE_KEYS.get(tok.lower())
        if field is not None and i + 1 < len(tokens):
            value = tokens[i + 1].strip()
            if field == "subnet" and subnet is None:
                subnet = value
            elif field == "nat" and nat_raw is None:
                nat_raw = value.lower()
            elif field == "dns_upstream" and dns_upstream is None:
                dns_upstream = value
            elif field == "dns_port" and port_raw is None:
                port_raw = value
            i += 2
            continue
        if ":" in tok and _IP_SHAPE_RE.fullmatch(tok.partition(":")[0]):
            if dns_upstream is None:
                dns_upstream, port_raw = _split_dns_port(tok, port_raw)
            i += 1
            continue
        if "/" in tok and subnet is None:
            subnet = tok
        elif _IP_SHAPE_RE.fullmatch(tok) and dns_upstream is None:
            dns_upstream = tok
        elif tok.lower() in _NAT_VALUES and nat_raw is None:
            nat_raw = tok.lower()
        elif _INT_RE.fullmatch(tok) and port_raw is None:
            port_raw = tok
        i += 1
    if dns_upstream is not None and port_raw is None:
        dns_upstream, port_raw = _split_dns_port(dns_upstream, port_raw)
    return (subnet, nat_raw in _NAT_ON, dns_upstream, _parse_port(port_raw))


def find_reports(text: str) -> list[tuple[str, bool, str | None, int | None]]:
    reports = []
    for line in text.splitlines():
        dev_m = _DEV_RE.search(line)
        if not dev_m:
            continue
        # Scan only after the device token so device digits are not
        # read as data.
        rest = line[dev_m.end():]
        values = _labeled_values(rest)
        if values is not None:
            if _plausible(*values):
                reports.append(values)
            continue
        values = _token_values(rest)
        if _plausible(*values):
            reports.append(values)
    return reports


def report(reports: list[tuple[str, bool, str | None, int | None]],
           source: str) -> int:
    if not reports:
        print(f"FAIL: no plausible wifi-nat-dns report (valid CIDR "
              f"subnet, NAT on/forward/enabled, DNS upstream IPv4, "
              f"dns_port 1..65535) in {source}")
        return 1
    subnets = sorted({r[0] for r in reports})
    upstreams = sorted({r[2] for r in reports if r[2] is not None})
    ports = sorted({r[3] for r in reports if r[3] is not None})
    print(f"PASS: {len(reports)} wifi-nat-dns report(s) from {source} "
          f"(subnets: {', '.join(subnets)}, NAT: enabled, "
          f"DNS upstream: {', '.join(upstreams)}, "
          f"dns_port: {', '.join(str(p) for p in ports)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="ESP32 wifi-nat-dns check from serial output.")
    parser.add_argument("--port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float, default=10.0, help="Seconds to read from --port")
    parser.add_argument("--file", help="Offline serial log to parse")
    parser.add_argument("--dry-run", action="store_true", help="Print what would happen; do not open a port or read a file")
    args = parser.parse_args()

    if args.dry_run:
        target = f"serial port {args.port} at {args.baud} baud for {args.duration}s" if args.port else f"file {args.file}"
        print(f"[dry-run] Would check wifi-nat-dns reports (valid CIDR "
              f"subnet, NAT on/forward/enabled, DNS upstream IPv4, "
              f"dns_port 1..65535 default 53) from {target}. "
              f"No port was opened.")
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
