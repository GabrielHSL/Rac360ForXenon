#!/usr/bin/env python3
"""Tests of the PIF to PNG converter on a hand-built picture.

Run: python3 tools/test_pif.py
"""

import struct
import unittest

from pif import PifError, csm1, pif_rgba, png_rgba


def make_pif(width, height, palette, pixels, fmt=0x13):
    """A PIF with the given palette (256 RGBA entries) and 8-bit pixels."""
    data = bytearray(0x420 + width * height)
    data[0:4] = b"2FIP"
    struct.pack_into("<3i", data, 8, width, height, fmt)
    data[0x20:0x20 + 1024] = b"".join(bytes(entry) for entry in palette)
    data[0x420:0x420 + width * height] = bytes(pixels)
    return bytes(data)


class PifTests(unittest.TestCase):
    def test_csm1_swaps_bits_3_and_4(self):
        self.assertEqual(csm1(0), 0)
        self.assertEqual(csm1(8), 0x10)
        self.assertEqual(csm1(0x10), 8)
        self.assertEqual(csm1(0x1F), 0x1F)

    def test_palette_and_pixels(self):
        palette = [(0, 0, 0, 0)] * 256
        palette[1] = (10, 20, 30, 0x40)  # alpha 0x40 is half, doubled to 0x80
        palette[csm1(2)] = (1, 2, 3, 0x80)
        data = make_pif(2, 1, palette, [1, 2])
        width, height, rgba = pif_rgba(data)
        self.assertEqual((width, height), (2, 1))
        self.assertEqual(rgba, bytes((10, 20, 30, 0x80, 1, 2, 3, 255)))

    def test_png_header(self):
        png = png_rgba(1, 1, bytes((1, 2, 3, 4)))
        self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack_from(">2I", png, 16), (1, 1))

    def test_pif_after_a_header(self):
        palette = [(0, 0, 0, 0)] * 256
        palette[1] = (9, 8, 7, 0x80)
        data = bytes(0x50) + make_pif(1, 1, palette, [1])
        width, height, rgba = pif_rgba(data, 0x50)
        self.assertEqual((width, height), (1, 1))
        self.assertEqual(rgba, bytes((9, 8, 7, 255)))

    def test_refuses_bad_pictures(self):
        palette = [(0, 0, 0, 0)] * 256
        with self.assertRaises(PifError):
            pif_rgba(b"nope")
        with self.assertRaises(PifError):
            pif_rgba(make_pif(2, 2, palette, [0, 1, 2, 3], fmt=0x14))
        with self.assertRaises(PifError):
            pif_rgba(make_pif(2, 2, palette, [0, 1]))  # short


if __name__ == "__main__":
    unittest.main()
