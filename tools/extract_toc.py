#!/usr/bin/env python3
"""Extract the Ratchet & Clank TOC content from an ISO, following the map.

The map is the JSON that rac_toc.py writes: global table groups and the level
headers' ranges, bindata and audio. Every reference is copied into its own
file with a SHA-256 in a manifest: with the size the TOC stores, or the one
probed from the lump's header when the TOC has only an LBA (a VAG or WAD
header; anything else is one sector). Only a reference with no size and no
probe is listed as skipped.

The ISO is only read, never written. The output tree is reproducible from the
ISO and the map.

Layout under --out:

    global/<group>/<index:03d>.bin
    level<NN>/<range>.bin              (data, gameplay_ntsc, gameplay_pal, occlusion)
    level<NN>/bindata/<index:02d>.bin
    manifest.json
"""

import argparse
import hashlib
import json
import os
import shutil
import struct
import sys

SECTOR = 2048
CHUNK = 1 << 20
# The run stops well before the disk does (the long-run plan's floor).
MIN_FREE_BYTES = 3 * 1024 ** 3


def fail(message):
    sys.exit(f"extract_toc: {message}")


def size_of(ref):
    """The reference's byte count: the TOC's, or the one probed from its header."""
    if ref.get("bytes") is not None:
        return ref["bytes"]
    probe = ref.get("probe")
    return probe["bytes"] if probe else None


def source_of(ref):
    """The reference named, with how its size was had when the TOC has none."""
    name = ref.get("group", "")
    if "scene" in ref:
        name = f"{name}[scene {ref['scene']}]"
    name = f"{name}[{ref['index']}]" if "index" in ref else name
    if ref.get("bytes") is None and ref.get("probe"):
        exact = ref["probe"]["exact"]
        return f"{name} (size probed{' from its header' if exact else ', one sector'})"
    return name


def jobs_of_map(toc_map):
    """Every extraction the map names: (relative path, lba, bytes or None, source)."""
    jobs = []
    for ref in toc_map["global_references"]:
        path = os.path.join("global", ref["group"], f"{ref['index']:03d}.bin")
        jobs.append((path, ref["lba"], size_of(ref), f"global {source_of(ref)}"))
    for level in toc_map["levels"]:
        if not level.get("present"):
            continue
        folder = f"level{level['id']:02d}"
        for name, rng in level["ranges"].items():
            if rng["sectors"]:
                jobs.append((os.path.join(folder, f"{name}.bin"), rng["lba"], rng["sectors"] * SECTOR,
                             f"level {level['id']} {name}"))
        for item in level["bindata"]:
            path = os.path.join(folder, "bindata", f"{item['index']:02d}.bin")
            jobs.append((path, item["lba"], item["bytes"], f"level {level['id']} bindata[{item['index']}]"))
        for item in level["audio"]:
            path = os.path.join(folder, "audio", f"{item['group']}-{item['index']:02d}.bin")
            jobs.append((path, item["lba"], size_of(item),
                         f"level {level['id']} {source_of(item)}"))
    return jobs


def copy_reference(fp, out_dir, path, lba, size, disc_bytes):
    """Copies one reference from the ISO; returns its SHA-256 and size."""
    target = os.path.join(out_dir, path)
    os.makedirs(os.path.dirname(target), exist_ok=True)
    fp.seek(lba * SECTOR)
    digest = hashlib.sha256()
    written = 0
    with open(target, "wb") as out:
        while written < size:
            data = fp.read(min(CHUNK, size - written))
            if not data:
                fail(f"leitura curta em {path} (LBA {lba}): {written} de {size}")
            out.write(data)
            digest.update(data)
            written += len(data)
    return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso")
    parser.add_argument("map", help="the JSON rac_toc.py wrote")
    parser.add_argument("--out", default="out/extract/rac1-pal/toc")
    parser.add_argument("--only", choices=("global", "levels"), help="extract just one part")
    parser.add_argument("--dry-run", action="store_true", help="list what would be extracted")
    args = parser.parse_args()

    if not os.path.isfile(args.iso):
        fail(f"arquivo não encontrado: {args.iso}")
    with open(args.map, encoding="utf-8") as fp:
        toc_map = json.load(fp)

    disc_bytes = os.path.getsize(args.iso)
    jobs = jobs_of_map(toc_map)
    if args.only == "global":
        jobs = [job for job in jobs if job[0].startswith("global/")]
    elif args.only == "levels":
        jobs = [job for job in jobs if job[0].startswith("level")]

    known = [job for job in jobs if job[2] is not None]
    skipped = [job for job in jobs if job[2] is None]
    total = sum(job[2] for job in known)
    print(f"referências:    {len(known)} com tamanho ({total} bytes), {len(skipped)} sem tamanho")
    if args.dry_run:
        for path, lba, size, source in known:
            print(f"  {path}  LBA {lba}  {size} bytes  ({source})")
        for path, lba, _, source in skipped:
            print(f"  pulado (sem tamanho): {source}  LBA {lba}")
        return

    free = shutil.disk_usage(os.path.dirname(os.path.abspath(args.out)) or ".").free
    if free - total < MIN_FREE_BYTES:
        fail(f"espaço insuficiente: {free} livres, {total} a extrair, piso {MIN_FREE_BYTES}")

    files = []
    done_bytes = 0
    with open(args.iso, "rb") as fp:
        for path, lba, size, source in known:
            if lba * SECTOR + size > disc_bytes:
                fail(f"{source} fora do disco: LBA {lba}")
            sha256 = copy_reference(fp, args.out, path, lba, size, disc_bytes)
            files.append({"path": path, "source": source, "lba": lba, "bytes": size, "sha256": sha256})
            done_bytes += size
            if len(files) % 100 == 0:
                print(f"  {done_bytes}/{total} bytes, {len(files)}/{len(known)} arquivos")

    manifest = {
        "schema": 1,
        "disc_id": toc_map.get("disc_id"),
        "iso": os.path.abspath(args.iso),
        "map": os.path.abspath(args.map),
        "files": files,
        "skipped": [{"source": source, "lba": lba} for _, lba, _, source in skipped],
        "total_bytes": done_bytes,
    }
    os.makedirs(args.out, exist_ok=True)
    path = os.path.join(args.out, "manifest.json")
    with open(path, "w", encoding="utf-8") as fp:
        json.dump(manifest, fp, indent=2, ensure_ascii=False)
        fp.write("\n")
    print(f"extraído:       {done_bytes} bytes em {len(files)} arquivos")
    print(f"pulados:        {len(skipped)} referências sem tamanho")
    print(f"manifesto:      {path}")


if __name__ == "__main__":
    main()
