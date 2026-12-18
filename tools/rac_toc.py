#!/usr/bin/env python3
"""Survey the Ratchet & Clank disc table of contents (TOC) at LBA 1500.

Reads the global table groups and the 19 level headers and writes a JSON map
of every sector reference. Layout ported from the OpenRAC extractor
(MIT, Copyright (c) 2026 Krystof "Lynder063" Malinda): extractor/disc.py.
"""

import argparse
import json
import os
import struct
import sys

SECTOR = 2048
TOC_LBA = 1500
TOC_SIZE = 0x2960
LEVEL_TABLE = 0x28C8
LEVEL_COUNT = 19
LEVEL_HEADER_SIZE = 0x2434
LEVEL_RANGES = ("data", "gameplay_ntsc", "gameplay_pal", "occlusion")

# Global table groups: (offset, slots, name, unit of the second word).
# Names follow Wrench's RacWadInfo; "lba" groups store sectors only.
GROUPS = (
    (0x008, 1, "debug_font", "sectors"), (0x010, 1, "save_game", "sectors"),
    (0x018, 28, "ratchet_sequences", "sectors"), (0x0f8, 20, "hud_sequences", "sectors"),
    (0x198, 1, "vendor", "sectors"), (0x1a0, 37, "vendor_audio", "sectors"),
    (0x2c8, 12, "help_controls", "sectors"), (0x328, 15, "help_moves", "sectors"),
    (0x3a0, 15, "help_weapons", "sectors"), (0x418, 14, "help_gadgets", "sectors"),
    (0x488, 7, "help_ss", "sectors"), (0x4c0, 7, "options_ss", "sectors"),
    (0x4f8, 1, "frontbin", "sectors"), (0x500, 81, "mission_ss", "sectors"),
    (0x788, 19, "planets", "sectors"), (0x820, 38, "unknown_stuff2", "sectors"),
    (0x950, 10, "goodies_images", "sectors"), (0x9a0, 19, "character_sketches", "sectors"),
    (0xa38, 19, "character_renders", "sectors"), (0xad0, 31, "skill_images", "sectors"),
    (0xbc8, 60, "epilogue_images", "sectors"), (0xda8, 30, "sketchbook", "sectors"),
    (0xe98, 4, "commercials", "sectors"), (0xeb8, 9, "item_images", "sectors"),
    (0xf00, 240, "qwark_boss_audio", "lba"), (0x12c0, 1, "irx", "sectors"),
    (0x12c8, 4, "spaceships", "sectors"), (0x12e8, 20, "unknown_animation", "sectors"),
    (0x1388, 6, "space_plates", "sectors"), (0x13b8, 1, "transition", "sectors"),
    (0x13c0, 36, "space_audio", "sectors"), (0x14e0, 1, "sound_bank", "sectors"),
    (0x14e8, 1, "unknown_wad", "sectors"), (0x14f0, 1, "music", "sectors"),
    (0x14f8, 1, "hud_header", "sectors"), (0x1500, 5, "hud_banks", "sectors"),
    (0x1528, 1, "all_text", "sectors"), (0x1530, 28, "unknown_things", "sectors"),
    (0x1610, 1, "post_credits_sequence", "sectors"),
    (0x1618, 18, "post_credits_audio", "sectors"),
    (0x16a8, 20, "credits_images_ntsc", "sectors"),
    (0x1748, 20, "credits_images_pal", "sectors"),
    (0x17e8, 2, "unknown_wads", "sectors"), (0x17f8, 88, "mpeg", "bytes"),
    (0x1ab8, 900, "help_audio", "lba"),
)


def fail(message):
    sys.exit(f"rac_toc: {message}")


def read_at(fp, lba, size):
    fp.seek(lba * SECTOR)
    data = fp.read(size)
    if len(data) != size:
        fail(f"leitura curta no LBA {lba}: {len(data)} de {size}")
    return data


# The bytes a lump without a size in the TOC is read as when its header gives none: one sector.
PROBE_BYTES = 2048


def probe_lump_size(fp, lba):
    """Returns (bytes, exact) for a lump at `lba`, from its first sector.

    Mirrors the port's probe_lump_size (port/assets/disc/toc.cpp): a VAG file
    starts with "VAGp" and stores its length big-endian at 0x0c; a WAD lump
    carries its compressed size at 3. Anything else is one sector, not exact.
    """
    head = read_at(fp, lba, PROBE_BYTES)
    if head[:4] == b"VAGp":
        length, = struct.unpack_from(">I", head, 0x0c)
        return 0x30 + length, True
    if head[:3] == b"WAD":
        length, = struct.unpack_from("<I", head, 3)
        return length, True
    return PROBE_BYTES, False


def survey(fp, disc_bytes, disc_id):
    toc = read_at(fp, TOC_LBA, TOC_SIZE)
    if struct.unpack_from("<II", toc) != (1, TOC_SIZE):
        fail("cabeçalho do TOC inesperado")

    refs = []
    for offset, slots, name, unit in GROUPS:
        for index in range(slots):
            at = offset + index * (4 if unit == "lba" else 8)
            lba, = struct.unpack_from("<I", toc, at)
            if not lba:
                continue
            size = None
            if unit != "lba":
                size = struct.unpack_from("<I", toc, at + 4)[0] * (SECTOR if unit == "sectors" else 1)
            if lba * SECTOR + (size or 0) > disc_bytes:
                fail(f"grupo {name}[{index}] fora do disco: LBA {lba}")
            entry = {"group": name, "index": index, "toc_offset": at, "lba": lba, "bytes": size}
            if unit == "lba":
                probed, exact = probe_lump_size(fp, lba)
                entry["probe"] = {"bytes": probed, "exact": exact}
            refs.append(entry)

    levels = []
    for level in range(LEVEL_COUNT):
        lba, sectors = struct.unpack_from("<II", toc, LEVEL_TABLE + level * 8)
        if not lba:
            levels.append({"id": level, "present": False})
            continue
        header = read_at(fp, lba, LEVEL_HEADER_SIZE)
        if struct.unpack_from("<II", header) != (level, LEVEL_HEADER_SIZE):
            fail(f"cabeçalho do nível {level} inesperado")
        ranges = {}
        for i, name in enumerate(LEVEL_RANGES):
            start, count = struct.unpack_from("<II", header, 8 + i * 8)
            ranges[name] = {"lba": start, "sectors": count}
        bindata = []
        for i in range(36):
            start, size = struct.unpack_from("<II", header, 0x28 + i * 8)
            if start:
                bindata.append({"index": i, "lba": start, "bytes": size})
        audio = []
        for i in range(15 + 30 * 74):
            start, = struct.unpack_from("<I", header, 0x148 + i * 4)
            if not start:
                continue
            probed, exact = probe_lump_size(fp, start)
            entry = {"lba": start, "probe": {"bytes": probed, "exact": exact}}
            if i < 15:
                entry.update({"group": "music", "index": i})
            else:
                scene, item = divmod(i - 15, 74)
                entry.update({"group": "scene_audio" if item < 6 else "scene_wad",
                              "scene": scene, "index": item})
            audio.append(entry)
        levels.append({"id": level, "present": True, "header_lba": lba,
                       "toc_size_sectors": sectors, "ranges": ranges,
                       "bindata": bindata, "audio": audio})

    return {"schema": 1, "disc_id": disc_id, "disc_bytes": disc_bytes,
            "toc": {"lba": TOC_LBA, "size": TOC_SIZE},
            "global_references": refs, "levels": levels}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso")
    parser.add_argument("--disc-id", default="rac1-pal")
    parser.add_argument("--out", default="out/toc")
    args = parser.parse_args()

    if not os.path.isfile(args.iso):
        fail(f"arquivo não encontrado: {args.iso}")

    with open(args.iso, "rb") as fp:
        disc_bytes = os.path.getsize(args.iso)
        result = survey(fp, disc_bytes, args.disc_id)

    os.makedirs(args.out, exist_ok=True)
    path = os.path.join(args.out, f"{args.disc_id}.json")
    with open(path, "w", encoding="utf-8") as fp:
        json.dump(result, fp, indent=2, ensure_ascii=False)
        fp.write("\n")

    levels = [l for l in result["levels"] if l.get("present")]
    refs = result["global_references"]
    known = sum(r["bytes"] for r in refs if r["bytes"])
    print(f"grupos globais: {len(refs)} referências ({known} bytes com tamanho conhecido)")
    print(f"níveis:         {len(levels)}/{LEVEL_COUNT} presentes")
    print(f"mapa:           {path}")


if __name__ == "__main__":
    main()
