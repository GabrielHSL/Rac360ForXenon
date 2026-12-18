#!/usr/bin/env python3
"""Tests of the TOC survey's lump-size probe (rac_toc.probe_lump_size).

Run: python3 tools/test_rac_toc.py
The probe mirrors the port's (port/assets/disc/toc.cpp): a VAG or WAD header
gives the lump's size; anything else is one sector, marked not exact.
"""

import io
import struct
import unittest

from rac_toc import PROBE_BYTES, probe_lump_size


class ProbeLumpSizeTests(unittest.TestCase):
    def test_a_vag_header_gives_its_length(self):
        head = bytearray(PROBE_BYTES)
        head[:4] = b"VAGp"
        struct.pack_into(">I", head, 0x0C, 0x1234)
        self.assertEqual(probe_lump_size(io.BytesIO(head), 0), (0x30 + 0x1234, True))

    def test_a_wad_header_gives_its_size(self):
        head = bytearray(PROBE_BYTES)
        head[:3] = b"WAD"
        struct.pack_into("<I", head, 3, 0x2468)
        self.assertEqual(probe_lump_size(io.BytesIO(head), 0), (0x2468, True))

    def test_anything_else_is_one_sector_not_exact(self):
        self.assertEqual(
            probe_lump_size(io.BytesIO(bytes(PROBE_BYTES)), 0), (PROBE_BYTES, False)
        )

    def test_a_short_read_fails(self):
        # A short read is fatal in the tool (the disc is never short).
        with self.assertRaises(SystemExit):
            probe_lump_size(io.BytesIO(b"short"), 0)


if __name__ == "__main__":
    unittest.main()
