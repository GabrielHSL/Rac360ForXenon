#!/usr/bin/env bash
# Builds the 32-bit runtime probe as a .xex: the patched runtime (patch set),
# our window table, the probe title and the xsdk library.
#
#   tools/ppc-probe/build_title.sh [xsdk tree] [toolchain prefix]
#
# The xsdk tree is the built clone (out/work/xsdk) whose build/libxsdk.a and
# src/xsdk.ld are linked in. The probe main is C++ over the patched guest.h.
set -euo pipefail

XSDK_TREE="${1:-out/work/xsdk}"
TOOLCHAIN="${2:-$HOME/xsdk-gcc/bin/powerpc-xsdk-elf-}"
HERE="$(cd "$(dirname "$0")" && pwd)"
PORT="$HERE/../../port"
OUT="$HERE/../../out/work/ppc-probe/title"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$OUT" "$WORK/runtime/include/openrac"
cp "$PORT/runtime/include/openrac/guest.h" "$WORK/runtime/include/openrac/guest.h"
cp "$PORT/runtime/memory.cpp" "$WORK/runtime/memory.cpp"
for patch_file in "$HERE"/patches/*.patch; do
    patch -s -p1 -d "$WORK" <"$patch_file"
done

CC="${TOOLCHAIN}gcc"
CXX="${TOOLCHAIN}g++"
FLAGS=(-DOPENRAC_32BIT -I "$WORK/runtime/include" -I "$PORT" -I "$PORT/runtime/include" -I "$PORT/common" -I "$XSDK_TREE/include" -I "$HERE/shim"
       -mcpu=cell -fno-pic -O2 -g)

"$CC" -std=gnu11 "${FLAGS[@]}" -c "$HERE/guest_windows.c" -o "$WORK/guest_windows.o"
"$CXX" -std=c++20 "${FLAGS[@]}" -Wall -Wextra -Werror -c "$HERE/title/probe_main.cpp" -o "$WORK/probe_main.o"
"$CXX" -std=c++20 "${FLAGS[@]}" -c "$WORK/runtime/memory.cpp" -o "$WORK/memory.o"
"$CXX" -std=c++20 "${FLAGS[@]}" -c "$PORT/common/log.cpp" -o "$WORK/log.o"
"$CXX" -std=c++20 "${FLAGS[@]}" -c "$PORT/runtime/guest.cpp" -o "$WORK/guest.o"

"$CXX" "${FLAGS[@]}" -static -nostdlib -T "$XSDK_TREE/src/xsdk.ld" \
    -o "$OUT/probe_title.elf" \
    "$WORK/probe_main.o" "$WORK/memory.o" "$WORK/guest.o" "$WORK/log.o" "$WORK/guest_windows.o" \
    -Wl,--start-group -lstdc++ "$XSDK_TREE/build/libxsdk.a" -lc -lm -lgcc -Wl,--end-group

python3 "$XSDK_TREE/tools/elf2xex.py" --title-id 0x52433631 --title-name "Rac360 runtime probe" \
    "$OUT/probe_title.elf" "$OUT/probe_title.xex"
echo "built: $OUT/probe_title.xex"
