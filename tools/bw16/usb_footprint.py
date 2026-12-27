"""Summarize linked USB contributions (not object file sizes or debug data)."""
import argparse
from collections import Counter
from pathlib import Path
import re
import subprocess


def report(elf, nm):
    print(elf)
    result = subprocess.check_output([nm, "-S", "-C", str(elf)], text=True, errors="replace")
    symbols = {}
    for line in result.splitlines():
        parts = line.split(None, 3)
        if len(parts) != 4 or parts[2] not in ("T", "t"):
            continue
        address, size, _, name = parts
        symbols[int(address, 16)] = (int(size, 16), name)
    groups = Counter()
    selected = []
    for size, name in symbols.values():
        for group, pattern in [
            ("menu/mock", "bw16UsbTestMenu|MockUsb"),
            ("parser/session", "bw16SerialParser|Bw16Session|Bw16SerialNet"),
            ("adapter", "Ch340|bw16PhysicalTransport|hardwareApproved"),
            ("CDC/CH34x", "cdc_acm_|ch34x_|cdc_host_"),
            ("IDF host", "usb_host_|usbh_|hcd_|hub_|enum_"),
        ]:
            if re.search(pattern, name):
                groups[group] += size
                selected.append((size, name))
                break
    print("Named text bytes", dict(groups))
    for size, name in sorted(selected, reverse=True)[:10]:
        print(size, name[:110])
    linked = Counter()
    with elf.with_suffix(".map").open(errors="replace") as source:
        for line in source:
            # Exclude discarded address-zero sections and debug ranges.
            hit = re.search(r"\b0x(42[0-9a-f]{6}|3c[0-9a-f]{6}|403[0-9a-f]{5})\s+0x([0-9a-f]+)\s+.*libusb\.a\(([^)]+)\)", line)
            if hit:
                linked[hit[3]] += int(hit[2], 16)
    print("Linked libusb text/rodata/IRAM", sum(linked.values()), linked.most_common())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path, nargs="+")
    parser.add_argument("--nm", default="xtensa-esp32s3-elf-nm")
    args = parser.parse_args()
    for file in args.elf:
        report(file, args.nm)
