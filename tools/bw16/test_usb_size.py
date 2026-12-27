"""Synthetic binary tables exercise the exact SCons validation function."""
import hashlib
import struct
import unittest
from usb_size import check_size


def table(end=0x480000, fs=0x480000):
    data = b"".join(struct.pack("<HBBII16sI", 0x50AA, kind, sub, start, size, b"test", 0)
                    for kind, sub, start, size in [
                        (1, 2, 0x9000, 0x6000), (0, 0, 0x10000, end-0x10000),
                        (1, 130, fs, 0xff0000-fs), (1, 3, 0xff0000, 0x10000)])
    return data + b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(data).digest()


class SizeTests(unittest.TestCase):
    def test_exact_fit(self):
        self.assertEqual(check_size(table(), 0x470000, 1 << 24), 0)

    def test_oversize(self):
        for size in [0, 0x470001, 0x471cb0]:
            with self.assertRaises(ValueError):
                check_size(table(), size, 1 << 24)

    def test_reserve(self):
        expanded = table(0x4b0000, 0x4b0000)
        self.assertEqual(check_size(expanded, 0x4a0000-102400, 1 << 24, 102400), 102400)
        with self.assertRaises(ValueError):
            check_size(expanded, 0x4a0000-102399, 1 << 24, 102400)

    def test_corrupt_overlap_and_chip(self):
        for image, chip in [(table()[:-1] + bytes([table()[-1] ^ 1]), 1 << 24),
                            (table(0x4b0000), 1 << 24), (table(), 1 << 23)]:
            with self.assertRaises(ValueError):
                check_size(image, 1, chip)


if __name__ == "__main__":
    unittest.main()
