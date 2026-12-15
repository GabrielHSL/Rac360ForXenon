#!/usr/bin/env python3
"""Classify the files extracted from the Ratchet & Clank TOC by their signature.

Reads the manifest extract_toc.py wrote and groups each file by what its first
bytes say it is, writing a JSON inventory (formats, counts, bytes, examples).
It only reads the extracted files.

The signatures are the ones seen on the disc; a file matching none is listed as
unknown, with its first four bytes, so a new format is noticed.
"""

import argparse
import collections
import json
import os
import struct
import sys


def classify(head):
    """The format a file's first bytes say it is."""
    if head[:3] == b"WAD":
        # WAD containers: "WAD" and a version/type byte that varies per file.
        return "wad"
    if head[:4] == b"\x00\x00\x01\xba":
        return "mpeg"
    if head[:4] == b"VAGp":
        return "vagp"  # a PS2 VAG sound, header first
    if head[:4] == b"2FIP":
        return "2fip"
    if head[:4] == b"WADX" or head[:4] == b"WADL":
        return "wad"
    if head[:4] == b"\x80\x00\x00\x00":
        return "level_data"  # the level data range's first word
    return "unknown"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", default="out/extract/rac1-pal/toc", nargs="?")
    parser.add_argument("--manifest", default=None, help="extract_toc.py's manifest (default: root/manifest.json)")
    parser.add_argument("--out", default="out/toc/asset-survey.json")
    args = parser.parse_args()

    manifest_path = args.manifest or os.path.join(args.root, "manifest.json")
    with open(manifest_path, encoding="utf-8") as fp:
        manifest = json.load(fp)

    formats = collections.defaultdict(lambda: {"files": 0, "bytes": 0, "examples": []})
    for entry in manifest["files"]:
        path = os.path.join(args.root, entry["path"])
        with open(path, "rb") as fp:
            head = fp.read(4)
        name = classify(head)
        record = formats[name]
        record["files"] += 1
        record["bytes"] += entry["bytes"]
        if len(record["examples"]) < 5:
            record["examples"].append(entry["path"])
        if name == "unknown":
            record.setdefault("first_bytes", collections.Counter())[head.hex()] += 1

    survey = {"schema": 1, "root": args.root, "manifest": manifest_path,
              "formats": {name: record for name, record in sorted(formats.items(), key=lambda kv: -kv[1]["bytes"])}}
    for name, record in survey["formats"].items():
        if "first_bytes" in record:
            record["first_bytes"] = dict(record["first_bytes"])

    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as fp:
        json.dump(survey, fp, indent=2, ensure_ascii=False)
        fp.write("\n")

    print(f"{'formato':12} {'arquivos':>9} {'MB':>10}")
    for name, record in survey["formats"].items():
        print(f"{name:12} {record['files']:9} {record['bytes']/1e6:10.1f}")
    print(f"inventário: {args.out}")


if __name__ == "__main__":
    main()
