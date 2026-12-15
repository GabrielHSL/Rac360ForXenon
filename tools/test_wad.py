#!/usr/bin/env python3
"""Tests of the WAD decompressor: the reference's vectors, built by hand.

Run: python3 tools/test_wad.py
The vectors are OpenRAC's extractor tests (MIT), extractor/test_formats.py,
WadTests, so the port is checked against the same streams.
"""

import struct
import unittest

from wad import WadError, wad


def compressed(payload: bytes) -> bytes:
    """A WAD stream holding `payload` as its only packet data."""
    return b"WAD" + struct.pack("<I", 16 + len(payload)) + bytes(9) + payload


class WadTests(unittest.TestCase):
    def test_empty_and_initial_literal(self):
        self.assertEqual(wad(compressed(b"")), b"")
        self.assertEqual(wad(compressed(b"\x15abcd")), b"abcd")

    def test_short_overlap_and_trailing_literal(self):
        self.assertEqual(wad(compressed(b"\x01abcd\x41\0!")), b"abcdddd!")

    def test_medium_and_extended_matches(self):
        self.assertEqual(wad(compressed(b"\x01abcd\x23\x0c\0")), b"abcdabcda")
        self.assertEqual(wad(compressed(b"\x01abcd\x20\x02\0\0")), b"abcd" + b"d" * 35)

    def test_far_match(self):
        # History from literal runs separated by no-op matches, then a far copy.
        payload = (b"\0\xff" + b"x" * 273 + b"\x11\0\0") * 61
        self.assertEqual(wad(compressed(payload + b"\x11\x04\0")), b"x" * (273 * 61 + 3))

    def test_block_skip_at_8192_bytes(self):
        payload = b"\x01abcd\x12\0\0"
        payload += bytes(8192 - len(payload)) + b"\x01efgh"
        self.assertEqual(wad(compressed(payload)), b"abcdefgh")

    def test_invalid_streams(self):
        for data in (b"WAD", compressed(b"\x01abc"), compressed(b"\x40\0"),
                     compressed(b"\x01abcd\x01efgh"), compressed(b"\x12\0\0")):
            with self.subTest(data=data[:20]), self.assertRaises(WadError):
                wad(data)
        with self.assertRaises(WadError):
            wad(compressed(b"\x01abcd"), limit=3)


if __name__ == "__main__":
    unittest.main()
