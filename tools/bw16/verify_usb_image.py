"""Check the experimental merged image against the stable partition table."""
from hashlib import sha256
from pathlib import Path
from struct import iter_unpack
import argparse


def verify(stable, experimental, merged):
    table = (experimental / "partitions.bin").read_bytes()
    if table != (stable / "partitions.bin").read_bytes():
        raise ValueError("partition layout differs from stable")
    entries = [(kind, subtype, offset, size)
               for magic, kind, subtype, offset, size, _, _ in iter_unpack("<HBBII16sI", table)
               if magic == 0x50AA]
    [(base, capacity)] = [(off, size) for kind, sub, off, size in entries if kind == sub == 0]
    image = merged.read_bytes()
    app = (experimental / "firmware.bin").read_bytes()
    boot = (experimental / "bootloader.bin").read_bytes()
    if not boot or not image.startswith(boot) or image[0x8000:0x8000+len(table)] != table:
        raise ValueError("bootloader or partition table mismatch")
    if not app or image[base:] != app or len(app) > capacity:
        raise ValueError("invalid or oversized application")
    if any(base < off < len(image) for _, _, off, _ in entries):
        raise ValueError("image overlaps a later partition")
    if b"BW16 USB Test" not in app or b"USB HW locked" not in app:
        raise ValueError("missing experimental menu labels")
    if b"BW16 USB Test" in (stable / "firmware.bin").read_bytes():
        raise ValueError("experimental menu present in stable")
    print(f"App {len(app)}/{capacity}, free {capacity-len(app)}, merged {len(image)}")
    print("SHA-256", sha256(image).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("stable", "experimental", "merged"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    verify(args.stable, args.experimental, args.merged)
