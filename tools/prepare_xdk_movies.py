#!/usr/bin/env python3
"""Prepare PAL R&C1 intro movies for the XDK/D3D9 runtime.

Extracts start_movies_alt[0..3] (DiscTable, PAL / start_level uses alt) from a
R&C1 PAL ISO and converts them to OMV2 using tools/pss_to_omv.

Output names match xdk_app:
  game:\movies\start_movies_alt_{0..3}.omv

Usage:
  python3 tools/prepare_xdk_movies.py --iso "ISO/Ratchet & Clank ...iso" --out out/game/movies
"""
import argparse, os, subprocess, sys, tempfile

# SCES-509.16 v2.00 PAL (DiscTable base 0x2EDD88). Verified against ISO.
# start_movies_alt[4] at offset 0x1A98: (sector,size)
PAL_ALT = [
    (88127, 37552132),
    (106464, 20119556),
    (116289, 25804804),
    (128890, 33161220),
]
SECTOR = 2048

def run(cmd):
    print("+", " ".join(cmd))
    subprocess.check_call(cmd)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--iso", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--pss-to-omv", default="build/pss_to_omv/pss_to_omv")
    ap.add_argument("--keep-pss", action="store_true")
    args = ap.parse_args()

    iso = args.iso
    out = args.out
    tool = args.pss_to_omv
    if not os.path.isfile(iso):
        sys.exit(f"ISO not found: {iso}")
    if not os.path.isfile(tool):
        # try build location
        alt = os.path.join(os.path.dirname(__file__), "..", "build", "pss_to_omv", "pss_to_omv")
        if os.path.isfile(alt): tool = alt
        else: sys.exit(f"pss_to_omv not found: {tool} (build tools/pss_to_omv first)")
    os.makedirs(out, exist_ok=True)

    with open(iso, "rb") as f:
        for i,(lsn,size) in enumerate(PAL_ALT):
            pss = os.path.join(out, f"start_movies_alt_{i}.pss")
            omv = os.path.join(out, f"start_movies_alt_{i}.omv")
            f.seek(lsn*SECTOR)
            data = f.read(size)
            if len(data) != size:
                sys.exit(f"short read for alt[{i}] lsn={lsn} size={size}")
            with open(pss, "wb") as o: o.write(data)
            print(f"extracted alt[{i}] -> {pss} ({size} bytes)")
            run([tool, "--omv2", pss, omv])
            if not args.keep_pss:
                os.remove(pss)
    print("done. copy", out, "to game:\\movies\\")

if __name__ == "__main__":
    main()
