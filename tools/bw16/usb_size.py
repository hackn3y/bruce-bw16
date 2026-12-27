"""Validate the actual ESP32-S3 binary partition table and padded application."""
import hashlib
import struct
from pathlib import Path


def check_size(table, app_bytes, chip_bytes, reserve=0):
    entries = []
    for pos in range(0, len(table), 32):
        row = table[pos:pos+32]
        if row[:2] == b"\xeb\xeb":
            if row[16:] != hashlib.md5(table[:pos]).digest():
                raise ValueError("partition checksum mismatch")
            break
        magic, kind, subtype, start, length, _, _ = struct.unpack("<HBBII16sI", row)
        if magic != 0x50AA or not length or start < 0x9000 or start + length > chip_bytes:
            raise ValueError("invalid partition bounds")
        entries.append((start, start + length, kind, subtype))
    else:
        raise ValueError("missing partition checksum")
    entries.sort()
    if any(a[1] > b[0] for a, b in zip(entries, entries[1:])):
        raise ValueError("overlapping partitions")
    [(start, end)] = [(lo, hi) for lo, hi, kind, sub in entries if kind == sub == 0]
    if start != 0x10000 or app_bytes <= 0:
        raise ValueError("unexpected factory offset or empty app")
    size = end - start
    free = size - app_bytes
    print(f"BW16 factory app {app_bytes}/{size} ({100*app_bytes/size:.2f}%), {free} bytes free")
    print(f"BW16 app alone / configured chip {app_bytes}/{chip_bytes} ({100*app_bytes/chip_bytes:.2f}%)")
    print(f"BW16 partition allocation {sum(b-a for a,b,_,_ in entries)}/{chip_bytes} bytes")
    if free < reserve:
        raise ValueError(f"factory partition requires {reserve} free bytes, got {free}")
    return free


def check_files(directory, reserve=0):
    root = Path(directory)
    return check_size((root / "partitions.bin").read_bytes(),
                      (root / "firmware.bin").stat().st_size, 16 * 1024 * 1024, reserve)
