#!/usr/bin/env python3
"""List and extract files from a PS2 ISO 9660 image without modifying it.

Walks the whole ISO 9660 tree, hashes every file and writes a manifest. With
--include (or --all) it also extracts the matching files to disk.
"""

import argparse
import fnmatch
import hashlib
import json
import os
import shutil
import struct
import sys

SECTOR = 2048
PVD_LBA = 16
CHUNK = 8 * 1024 * 1024


def fail(message):
    sys.exit(f"extract_iso: {message}")


def read_at(fp, offset, size):
    fp.seek(offset)
    data = fp.read(size)
    if len(data) != size:
        fail(f"leitura curta em {offset:#x}: {len(data)} de {size}")
    return data


def both32(data, off):
    le = struct.unpack_from("<I", data, off)[0]
    be = struct.unpack_from(">I", data, off + 4)[0]
    if le != be:
        fail(f"campo both-endian inconsistente em {off}: {le} != {be}")
    return le


def read_pvd(fp):
    pvd = read_at(fp, PVD_LBA * SECTOR, SECTOR)
    if pvd[0] != 1 or pvd[1:6] != b"CD001":
        fail("não é ISO 9660 com setores de 2048 bytes (PVD ausente)")
    root = pvd[156:190]
    return both32(root, 2), both32(root, 10)


def parse_dir(data, prefix):
    pos = 0
    entries = []
    while pos < len(data):
        length = data[pos]
        if length == 0:
            pos = (pos // SECTOR + 1) * SECTOR
            continue
        rec = data[pos:pos + length]
        name_len = rec[32]
        raw = rec[33:33 + name_len]
        if raw not in (b"\x00", b"\x01"):
            name = raw.decode("ascii", "replace").split(";")[0]
            entries.append({
                "path": prefix + name,
                "lba": both32(rec, 2),
                "size": both32(rec, 10),
                "is_dir": bool(rec[25] & 0x02),
            })
        pos += length
    return entries


def walk(fp, lba, size, prefix=""):
    for entry in parse_dir(read_at(fp, lba * SECTOR, size), prefix):
        if entry["is_dir"]:
            yield from walk(fp, entry["lba"], entry["size"], entry["path"] + "/")
        else:
            yield entry


def hash_file(fp, lba, size):
    fp.seek(lba * SECTOR)
    digest = hashlib.sha256()
    left = size
    while left:
        chunk = fp.read(min(CHUNK, left))
        if not chunk:
            fail("leitura curta durante o hash")
        digest.update(chunk)
        left -= len(chunk)
    return digest.hexdigest()


def copy_file(fp, entry, dest):
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    fp.seek(entry["lba"] * SECTOR)
    left = entry["size"]
    with open(dest, "wb") as out:
        while left:
            chunk = fp.read(min(CHUNK, left))
            if not chunk:
                fail("leitura curta durante a extração")
            out.write(chunk)
            left -= len(chunk)


def matches(path, patterns):
    low = path.lower()
    return any(fnmatch.fnmatchcase(low, pat.lower()) for pat in patterns)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso")
    parser.add_argument("--out", default="out/extract", help="pasta de saída")
    parser.add_argument("--include", action="append", default=[], metavar="GLOB",
                        help="extrai arquivos que casarem (pode repetir); padrão: só manifesto")
    parser.add_argument("--all", action="store_true", help="extrai todos os arquivos")
    parser.add_argument("--force", action="store_true", help="extrai mesmo sem espaço livre suficiente")
    args = parser.parse_args()

    if not os.path.isfile(args.iso):
        fail(f"arquivo não encontrado: {args.iso}")

    with open(args.iso, "rb") as fp:
        root_lba, root_size = read_pvd(fp)
        entries = list(walk(fp, root_lba, root_size))
        for entry in entries:
            entry["sha256"] = hash_file(fp, entry["lba"], entry["size"])

        total = sum(entry["size"] for entry in entries)
        selected = entries if args.all else [e for e in entries if matches(e["path"], args.include)]

        if selected:
            need = sum(e["size"] for e in selected)
            free = shutil.disk_usage(args.out if os.path.isdir(args.out) else ".").free
            if need > free and not args.force:
                fail(f"sem espaço: precisa {need} bytes, livre {free} (use --force para tentar)")

        for entry in selected:
            dest = os.path.join(args.out, "files", entry["path"])
            copy_file(fp, entry, dest)
            entry["extracted"] = dest

    manifest = {
        "tool": "extract_iso",
        "iso": os.path.abspath(args.iso),
        "out": os.path.abspath(args.out),
        "file_count": len(entries),
        "total_bytes": total,
        "extracted_count": len(selected),
        "files": entries,
    }
    os.makedirs(args.out, exist_ok=True)
    manifest_path = os.path.join(args.out, "manifest.json")
    with open(manifest_path, "w", encoding="utf-8") as out:
        json.dump(manifest, out, indent=2, ensure_ascii=False)
        out.write("\n")

    print(f"arquivos:  {len(entries)}  ({total} bytes)")
    print(f"extraídos: {len(selected)}")
    print(f"manifesto: {manifest_path}")


if __name__ == "__main__":
    main()
