#!/usr/bin/env python3
"""Tests of the vendored xsdk XEX packager (tools/elf2xex.py) on a minimal PowerPC ELF.

Run: python3 tools/test_elf2xex.py
The fixture (tools/testdata/elf2xex/minimal-ppc.bin) is a tiny xsdk-linked ELF, so the test
needs no toolchain: it packs it and checks the XEX2 it gets.
"""

import pathlib
import subprocess
import sys
import tempfile
import unittest

TOOLS = pathlib.Path(__file__).resolve().parent
SCRIPT = TOOLS / "elf2xex.py"
FIXTURE = TOOLS / "testdata" / "elf2xex" / "minimal-ppc.bin"


def pack(elf: pathlib.Path, xex: pathlib.Path, *options: str) -> subprocess.CompletedProcess:
    """Runs the packager on `elf` into `xex`."""
    return subprocess.run(
        [sys.executable, str(SCRIPT), *options, str(elf), str(xex)],
        capture_output=True,
        text=True,
    )


class Elf2XexTests(unittest.TestCase):
    def test_minimal_elf_becomes_an_xex2(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / "minimal.xex"
            run = pack(FIXTURE, out)
            self.assertEqual(run.returncode, 0, run.stderr)
            data = out.read_bytes()
            self.assertEqual(data[:4], b"XEX2")
            self.assertGreater(len(data), 4)

    def test_the_same_elf_gives_the_same_xex(self):
        with tempfile.TemporaryDirectory() as tmp:
            first = pathlib.Path(tmp) / "a.xex"
            second = pathlib.Path(tmp) / "b.xex"
            self.assertEqual(pack(FIXTURE, first).returncode, 0)
            self.assertEqual(pack(FIXTURE, second).returncode, 0)
            self.assertEqual(first.read_bytes(), second.read_bytes())

    def test_the_title_id_and_name_are_in_the_xex(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / "titled.xex"
            run = pack(FIXTURE, out, "--title-id", "4F520001", "--title-name", "OpenRAC Test")
            self.assertEqual(run.returncode, 0, run.stderr)
            data = out.read_bytes()
            self.assertIn(b"4F520001", data)
            self.assertIn(b"OpenRAC Test", data)

    def test_a_non_elf_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            bad = pathlib.Path(tmp) / "bad.elf"
            bad.write_bytes(b"not an elf at all")
            self.assertNotEqual(pack(bad, pathlib.Path(tmp) / "bad.xex").returncode, 0)


if __name__ == "__main__":
    unittest.main()
