#!/usr/bin/env python3
"""Match an ingest manifest against the known disc identities in data/discs.toml.

Reads the manifest written by tools/ingest_iso.py, finds the disc by its
strongest hash (sha256, then sha1, md5, crc32+size) and writes an enriched
match manifest to out/match/<id>.json.
"""

import argparse
import json
import os
import sys
import tomllib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_DISCS = os.path.join(ROOT, "data", "discs.toml")
DEFAULT_INGEST = os.path.join(ROOT, "out", "ingest")
DEFAULT_OUT = os.path.join(ROOT, "out", "match")


def fail(message):
    sys.exit(f"match_disc: {message}")


def latest_manifest(directory):
    if not os.path.isdir(directory):
        return None
    files = [
        os.path.join(directory, name)
        for name in os.listdir(directory)
        if name.endswith(".json")
    ]
    return max(files, key=os.path.getmtime) if files else None


def find_match(manifest, discs):
    hashes = manifest.get("hashes", {})
    size = manifest.get("size")
    for key in ("sha256", "sha1", "md5"):
        value = hashes.get(key)
        if not value:
            continue
        hits = [disc for disc in discs if disc.get(key) == value]
        if hits:
            return hits[0], key
    if hashes.get("crc32"):
        hits = [
            disc
            for disc in discs
            if disc.get("crc32") == hashes["crc32"] and disc.get("size") == size
        ]
        if hits:
            return hits[0], "crc32+size"
    return None, None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", nargs="?", help="manifesto de ingestão (padrão: o mais recente em out/ingest/)")
    parser.add_argument("--discs", default=DEFAULT_DISCS, help="tabela de identidades TOML")
    parser.add_argument("--out", default=DEFAULT_OUT, help="pasta de saída do manifesto casado")
    args = parser.parse_args()

    manifest_path = args.manifest or latest_manifest(DEFAULT_INGEST)
    if not manifest_path:
        fail("nenhum manifesto em out/ingest/; rode tools/ingest_iso.py primeiro")
    if not os.path.isfile(manifest_path):
        fail(f"manifesto não encontrado: {manifest_path}")

    with open(manifest_path, encoding="utf-8") as fp:
        manifest = json.load(fp)
    with open(args.discs, "rb") as fp:
        discs = tomllib.load(fp).get("disc", [])

    hit, matched_by = find_match(manifest, discs)
    if hit is None:
        fail(f"disco sem correspondência ({manifest.get('serial', '?')})")

    result = {
        "manifest": os.path.abspath(manifest_path),
        "matched_by": matched_by,
        "disc": hit,
    }
    os.makedirs(args.out, exist_ok=True)
    out_path = os.path.join(args.out, f"{hit['id']}.json")
    with open(out_path, "w", encoding="utf-8") as fp:
        json.dump(result, fp, indent=2, ensure_ascii=False)
        fp.write("\n")

    print(f"disco:  {hit['id']}  ({hit['title']}, {hit['region']}, {hit['serial']} v{disc_version(hit)})")
    print(f"casado: {matched_by}")
    print(f"decomp: {hit['decomp_project']} @ {hit['decomp_commit'][:12]}  ({hit['decomp_dir']})")
    print(f"saída:  {out_path}")


def disc_version(hit):
    return hit.get("disc_version", "?")


if __name__ == "__main__":
    main()
