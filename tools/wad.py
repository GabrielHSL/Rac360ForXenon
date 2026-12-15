#!/usr/bin/env python3
"""Decompress a Ratchet & Clank WAD stream.

Most files on the disc are stored compressed in a WAD stream, which the game's
func_0020C468 decompresses: a 16-byte header ("WAD", the stream's size at +3),
then LZO-like packets: literal runs, three match forms, and up to three
trailing literals in the low bits of each match. A zero-distance long match of
length 1 is a no-op; any other length skips to the next 0x2000-byte block,
which the game refills by DMA.

Ported from OpenRAC's extractor (MIT, Copyright (c) 2026 Krystof "Lynder063"
Malinda): extractor/formats.py, wad(). The format is the game's; the code
follows that reference.
"""

import struct
import sys

HEADER = 16
BLOCK = 0x2000
DEFAULT_LIMIT = 64 << 20


class WadError(Exception):
    """A stream that is not a valid WAD compression."""


def wad(data: bytes, limit: int = DEFAULT_LIMIT) -> bytes:
    """The decompressed bytes of `data`, at most `limit` of them."""
    if len(data) < HEADER:
        raise WadError("expected WAD compression header")
    if data[:3] != b"WAD":
        raise WadError("expected WAD compression header")
    end, = struct.unpack_from("<I", data, 3)
    if not HEADER <= end <= len(data):
        raise WadError("invalid compressed WAD size")

    pos = HEADER
    out = bytearray()

    def literal(count):
        nonlocal pos
        if pos + count > end or len(out) + count > limit:
            raise WadError("WAD literal exceeds input or output limit")
        out.extend(data[pos:pos + count])
        pos += count

    if pos < end and data[pos] > 0x11:
        pos += 1
        literal(data[pos - 1] - 0x11)
    # The retail game traps on a literal run that follows literals.
    needs_match = bool(out)
    while pos < end:
        tag = data[pos]
        pos += 1
        if tag < 0x10:
            if needs_match:
                raise WadError("consecutive WAD literal runs")
            if tag:
                count = tag + 3
            elif pos < end:
                count = data[pos] + 18
                pos += 1
            else:
                raise WadError("truncated WAD packet")
            literal(count)
            needs_match = True
            continue
        if tag >= 0x40:
            if pos >= end:
                raise WadError("truncated WAD packet")
            distance = 1 + ((tag >> 2) & 7) + data[pos] * 8
            pos += 1
            count = (tag >> 5) + 1
        else:
            count = tag & 31 if tag >= 0x20 else tag & 7
            if not count:
                if pos >= end:
                    raise WadError("truncated WAD packet")
                count = data[pos] + (31 if tag >= 0x20 else 7)
                pos += 1
            if pos + 2 > end:
                raise WadError("truncated WAD packet")
            lo, hi = data[pos], data[pos + 1]
            pos += 2
            if tag >= 0x20:
                count += 2
                distance = 1 + (lo >> 2) + hi * 64
            else:
                distance = (tag & 8) * 2048 + (lo >> 2) + hi * 64
                if distance:
                    distance += 0x4000
                    count += 2
                elif count == 1:
                    count = 0
                else:
                    pos = HEADER + (pos - HEADER + BLOCK - 1) // BLOCK * BLOCK
                    if pos > end:
                        raise WadError("WAD block skip exceeds compressed size")
                    needs_match = False
                    continue
        if distance > len(out) or len(out) + count > limit:
            raise WadError("WAD match exceeds history or output limit")
        # An overlapping copy repeats its last `distance` bytes, as the game's byte loop does.
        start = len(out) - distance
        if distance >= count:
            out += out[start:start + count]
        else:
            out += (out[start:] * (count // distance + 1))[:count]
        trailing = data[pos - 2] & 3
        if trailing:
            if pos + trailing > end or len(out) + trailing > limit:
                raise WadError("WAD literal exceeds input or output limit")
            out += data[pos:pos + trailing]
            pos += trailing
        needs_match = trailing != 0
    return bytes(out)


def is_wad(data: bytes) -> bool:
    """Whether these first bytes are a WAD stream's."""
    return data[:3] == b"WAD"


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: wad.py <compressed> <output>")
    with open(sys.argv[1], "rb") as fp:
        data = fp.read()
    plain = wad(data)
    with open(sys.argv[2], "wb") as fp:
        fp.write(plain)
    print(f"{len(data)} -> {len(plain)} bytes")


if __name__ == "__main__":
    main()
