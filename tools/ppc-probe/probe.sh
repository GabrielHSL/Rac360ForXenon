#!/usr/bin/env bash
# Whether the port's runtime compiles for the Xbox 360's 32-bit PowerPC, and
# what it needs to: host shims for the calls the console does not have, and a
# fallback for __int128 (which powerpc-xsdk-elf lacks).
#
#   tools/ppc-probe/probe.sh [port dir] [toolchain prefix]
#
# It compiles (syntax only) runtime/memory.cpp and runtime/guest.cpp with the
# xsdk toolchain. This proves compilation, not behaviour: the shims declare the
# calls, they do not implement them, and the 4 GB reservation still needs a
# 32-bit path (docs/10-arquitetura/BACKEND-360-DO-PORT.md).
set -euo pipefail

PORT="${1:-port}"
TOOLCHAIN="${2:-$HOME/xsdk-gcc/bin/powerpc-xsdk-elf-}"
HERE="$(cd "$(dirname "$0")" && pwd)"
PROBE="$(mktemp -d)"
trap 'rm -rf "$PROBE"' EXIT

# The shim headers, with the patched guest.h first on the include path.
cp -a "$HERE/shim" "$PROBE/shim"
cp "$PORT/runtime/include/openrac/guest.h" "$PROBE/shim/openrac/guest.h"
patch -s "$PROBE/shim/openrac/guest.h" <"$HERE/guest-int128.patch"

status=0
for source in memory guest; do
    errors=$("${TOOLCHAIN}g++" -std=c++20 -fsyntax-only -I "$PROBE/shim" -I "$PORT" -I "$PORT/runtime/include" \
        "$PORT/runtime/$source.cpp" 2>&1 | grep -c "error" || true)
    echo "$source.cpp: $errors errors"
    if [ "$errors" -ne 0 ]; then
        "${TOOLCHAIN}g++" -std=c++20 -fsyntax-only -I "$PROBE/shim" -I "$PORT" -I "$PORT/runtime/include" \
            "$PORT/runtime/$source.cpp" 2>&1 | grep "error" | head -5
        status=1
    fi
done
exit "$status"
