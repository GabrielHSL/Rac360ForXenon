#!/usr/bin/env python3
"""Convert Ratchet & Clank PIF pictures ("2FIP") to PNG.

A PIF is the PS2's 8-bit indexed picture: the magic "2FIP", the width at +8,
the height at +0xC, the format at +0x10 (0x13: PSMT8), the 256-entry RGBA32
palette (CSM1) at +0x20 and the pixels at +0x420. The GS reads a CSM1 palette
with index bits 3 and 4 swapped, and the PS2's alpha runs 0..0x80, 0x80 being
opaque, so it is doubled here. The layout is from OpenRAC's extractor (MIT):
extractor/formats.py (Texture) and extractor/level.py (PIF_SIZE/PIF_CLUT/PIF_PIXELS).

One file:

    pif.py global/help_controls/000.bin out.png

A whole expanded tree:

    pif.py --manifest out/extract/rac1-pal/wad/manifest.json \\
           --root out/extract/rac1-pal/wad --out out/extract/rac1-pal/png
"""

import argparse
import hashlib
import json
import os
import struct
import sys
import zlib

PIF_SIZE, PIF_CLUT, PIF_PIXELS = 0x08, 0x20, 0x420
PIF_MAGIC = b"2FIP"
PSMT8 = 0x13


class PifError(Exception):
    """Bytes that are not a PIF this converter takes."""


def is_pif(data: bytes, offset: int = 0) -> bool:
    return data[offset:offset + 4] == PIF_MAGIC


def csm1(index: int) -> int:
    """The palette entry a CSM1 index reads: bits 3 and 4 swapped."""
    return (index & ~0x18) | ((index & 8) << 1) | ((index & 0x10) >> 1)


def pif_rgba(data: bytes, offset: int = 0):
    """(width, height, RGBA bytes) of the PIF at `offset`."""
    if not is_pif(data, offset):
        raise PifError("not a PIF (no 2FIP magic)")
    width, height, fmt = struct.unpack_from("<3i", data, offset + PIF_SIZE)
    if fmt != PSMT8:
        raise PifError(f"unsupported PIF format 0x{fmt:X}")
    if not (0 < width <= 4096 and 0 < height <= 4096):
        raise PifError(f"unsupported PIF size {width}x{height}")
    need = offset + PIF_PIXELS + width * height
    if len(data) < need:
        raise PifError(f"short PIF: {len(data)} bytes, {need} needed")
    palette = data[offset + PIF_CLUT:offset + PIF_CLUT + 1024]
    pixels = data[offset + PIF_PIXELS:offset + PIF_PIXELS + width * height]
    colours = []
    for index in range(256):
        r, g, b, a = palette[csm1(index) * 4:csm1(index) * 4 + 4]
        colours.append((r, g, b, min(255, a * 2)))
    rgba = bytearray()
    for pixel in pixels:
        r, g, b, a = colours[pixel]
        rgba += bytes((r, g, b, a))
    return width, height, bytes(rgba)


def png_chunk(kind: bytes, payload: bytes) -> bytes:
    return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload))


def png_rgba(width: int, height: int, rgba: bytes) -> bytes:
    """An 8-bit RGBA PNG."""
    stride = width * 4
    rows = b"".join(b"\0" + rgba[y * stride:(y + 1) * stride] for y in range(height))
    header = struct.pack(">2I5B", width, height, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", header)
            + png_chunk(b"IDAT", zlib.compress(rows, 9)) + png_chunk(b"IEND", b""))


def find_pif(data: bytes, search: int = 0x1000) -> int:
    """The offset of the first PIF in the first `search` bytes, or -1.

    Some files hold a small header before the picture."""
    if is_pif(data):
        return 0
    return data.find(PIF_MAGIC, 0, search)


def convert_file(source: str, target: str) -> tuple:
    with open(source, "rb") as fp:
        data = fp.read()
    offset = find_pif(data)
    if offset < 0:
        raise PifError("no PIF found")
    width, height, rgba = pif_rgba(data, offset)
    os.makedirs(os.path.dirname(target) or ".", exist_ok=True)
    with open(target, "wb") as fp:
        fp.write(png_rgba(width, height, rgba))
    return width, height, offset


def convert_tree(manifest_path: str, root: str, out: str):
    with open(manifest_path, encoding="utf-8") as fp:
        manifest = json.load(fp)
    converted, skipped = [], []
    for entry in manifest["files"]:
        source = os.path.join(root, entry["path"])
        target = os.path.join(out, os.path.splitext(entry["path"])[0] + ".png")
        try:
            width, height, offset = convert_file(source, target)
        except PifError as error:
            skipped.append({"path": entry["path"], "reason": str(error)})
            continue
        converted.append({"path": target, "width": width, "height": height, "pif_offset": offset})
    result = {"schema": 1, "source": os.path.abspath(manifest_path), "files": converted, "skipped": skipped}
    path = os.path.join(out, "manifest.json")
    os.makedirs(out, exist_ok=True)
    with open(path, "w", encoding="utf-8") as fp:
        json.dump(result, fp, indent=2, ensure_ascii=False)
        fp.write("\n")
    return converted, skipped, path


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("source", nargs="?")
    parser.add_argument("target", nargs="?")
    parser.add_argument("--manifest")
    parser.add_argument("--root", default="out/extract/rac1-pal/wad")
    parser.add_argument("--out", default="out/extract/rac1-pal/png")
    args = parser.parse_args()

    if args.manifest:
        converted, skipped, path = convert_tree(args.manifest, args.root, args.out)
        print(f"convertidos: {len(converted)} PIF; pulados: {len(skipped)}")
        print(f"manifesto:   {path}")
    elif args.source and args.target:
        width, height, offset = convert_file(args.source, args.target)
        print(f"{width}x{height} (PIF at {offset:#x}) -> {args.target}")
    else:
        parser.error("give a source and target, or --manifest")


if __name__ == "__main__":
    main()
