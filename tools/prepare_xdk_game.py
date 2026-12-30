#!/usr/bin/env python3
"""Prepare an XDK game folder (no proprietary assets included).

Creates the layout expected by the XDK/D3D9 runtime:
  <out>/default.xex
  <out>/movies/start_movies_alt_*.omv
  <out>/rac1/<region>/level_XX/...

It only copies/converts files you provide. It does NOT extract copyrighted game
assets by itself beyond reading the user's ISO for movie sectors when requested.

Examples:
  python3 tools/prepare_xdk_game.py --out out/game --xex build-xdk-wine/openrac_d3d9/default_d3d9.xex \
    --iso "ISO/Ratchet & Clank (Europe)...iso" --levels-dir /path/to/exported/rac1/pal --region pal
"""
import argparse, os, shutil, subprocess, sys

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--xex")
    ap.add_argument("--iso", help="PAL R&C1 ISO for intro movie extraction")
    ap.add_argument("--movies-dir", help="Existing movies dir to copy")
    ap.add_argument("--levels-dir", help="Exported levels dir (contains level_00/...) to copy")
    ap.add_argument("--region", default="pal")
    args = ap.parse_args()

    out = args.out
    os.makedirs(out, exist_ok=True)
    if args.xex:
        if not os.path.isfile(args.xex): sys.exit(f"xex not found: {args.xex}")
        shutil.copy2(args.xex, os.path.join(out, "default.xex"))
        print("copied xex")

    movies_out = os.path.join(out, "movies")
    if args.movies_dir:
        if not os.path.isdir(args.movies_dir): sys.exit(f"movies dir not found: {args.movies_dir}")
        os.makedirs(movies_out, exist_ok=True)
        for n in os.listdir(args.movies_dir):
            if n.lower().endswith(('.omv','.pss')):
                shutil.copy2(os.path.join(args.movies_dir,n), os.path.join(movies_out,n))
        print("copied movies from", args.movies_dir)
    elif args.iso:
        cmd = [sys.executable, os.path.join(os.path.dirname(__file__), "prepare_xdk_movies.py"), "--iso", args.iso, "--out", movies_out]
        print("+", " ".join(cmd))
        subprocess.check_call(cmd)

    if args.levels_dir:
        if not os.path.isdir(args.levels_dir): sys.exit(f"levels dir not found: {args.levels_dir}")
        dst = os.path.join(out, "rac1", args.region)
        os.makedirs(dst, exist_ok=True)
        # copy level_* dirs
        for n in sorted(os.listdir(args.levels_dir)):
            src = os.path.join(args.levels_dir, n)
            if os.path.isdir(src) and n.startswith("level_"):
                dstd = os.path.join(dst, n)
                if os.path.exists(dstd): shutil.rmtree(dstd)
                shutil.copytree(src, dstd)
                print("copied", n)
        print("levels copied to", dst)

    print("game folder ready:", out)
    print("expected layout: default.xex, movies/, rac1/<region>/level_XX/")

if __name__ == "__main__":
    main()
