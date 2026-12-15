#!/usr/bin/env python3
"""Decompress the WAD files of an extract_toc.py manifest into a tree of plain files.

Each file whose first bytes are a WAD stream is decompressed (wad.py) into the
same relative path under --out; the others are listed as skipped. Writes a
manifest in the shape survey_toc.py reads, with each file's SHA-256.
"""

import argparse
import hashlib
import json
import os
import shutil
import sys

from wad import WadError, is_wad, wad

MIN_FREE_BYTES = 1 << 30


def fail(message):
    sys.exit(f"expand_wad: {message}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", default="out/extract/rac1-pal/toc", nargs="?")
    parser.add_argument("--manifest", default=None)
    parser.add_argument("--out", default="out/extract/rac1-pal/wad")
    parser.add_argument("--limit", type=int, default=64 << 20, help="the most bytes one file may expand to")
    args = parser.parse_args()

    manifest_path = args.manifest or os.path.join(args.root, "manifest.json")
    with open(manifest_path, encoding="utf-8") as fp:
        manifest = json.load(fp)

    free = shutil.disk_usage(os.path.dirname(os.path.abspath(args.out)) or ".").free
    if free < MIN_FREE_BYTES:
        fail(f"espaço insuficiente: {free} bytes livres")

    files = []
    skipped = []
    total = 0
    for entry in manifest["files"]:
        source = os.path.join(args.root, entry["path"])
        with open(source, "rb") as fp:
            data = fp.read()
        if not is_wad(data):
            skipped.append({"path": entry["path"], "reason": "not a WAD stream"})
            continue
        try:
            plain = wad(data, args.limit)
        except WadError as error:
            skipped.append({"path": entry["path"], "reason": str(error)})
            continue
        target = os.path.join(args.out, entry["path"])
        os.makedirs(os.path.dirname(target), exist_ok=True)
        with open(target, "wb") as fp:
            fp.write(plain)
        files.append({"path": entry["path"], "bytes": len(plain), "compressed_bytes": len(data),
                      "sha256": hashlib.sha256(plain).hexdigest()})
        total += len(plain)

    os.makedirs(args.out, exist_ok=True)
    out_manifest = {"schema": 1, "source": os.path.abspath(manifest_path), "files": files, "skipped": skipped,
                    "total_bytes": total}
    path = os.path.join(args.out, "manifest.json")
    with open(path, "w", encoding="utf-8") as fp:
        json.dump(out_manifest, fp, indent=2, ensure_ascii=False)
        fp.write("\n")
    print(f"expandidos: {len(files)} arquivos, {total} bytes; pulados: {len(skipped)}")
    print(f"manifesto:  {path}")


if __name__ == "__main__":
    main()
