#!/usr/bin/env bash
# Whether the port's runtime compiles for the Xbox 360's 32-bit PowerPC, and
# what it needs to: host shims for the calls the console does not have, the
# patches in patches/ (a 128-bit fallback, G() through the guest's windows, and
# the 32-bit Memory), and guest_windows.c, our windowed translation.
#
#   tools/ppc-probe/probe.sh [port dir] [toolchain prefix]
#
# It compiles (syntax only) runtime/memory.cpp, runtime/guest.cpp and
# guest_windows.c with the xsdk toolchain, with OPENRAC_32BIT defined. This
# proves compilation, not behaviour: the shims declare the calls, they do not
# implement them, and nothing here has run on the console.
set -euo pipefail

PORT="${1:-port}"
TOOLCHAIN="${2:-$HOME/xsdk-gcc/bin/powerpc-xsdk-elf-}"
HERE="$(cd "$(dirname "$0")" && pwd)"
PROBE="$(mktemp -d)"
trap 'rm -rf "$PROBE"' EXIT

# The patched files, at their paths in the port, the shims first on the include path.
mkdir -p "$PROBE/tree/runtime/include/openrac"
cp "$PORT/runtime/include/openrac/guest.h" "$PROBE/tree/runtime/include/openrac/guest.h"
cp "$PORT/runtime/memory.cpp" "$PROBE/tree/runtime/memory.cpp"
for patch_file in "$HERE"/patches/*.patch; do
    patch -s -p1 -d "$PROBE/tree" <"$patch_file"
done
cp -a "$HERE/shim" "$PROBE/shim"
cp "$HERE/guest_windows.c" "$PROBE/guest_windows.c"

FLAGS=(-DOPENRAC_32BIT -I "$PROBE/tree/runtime/include" -I "$PROBE/shim" -I "$PORT" -I "$PORT/runtime/include")
status=0

check() {
    local name="$1"
    shift
    local count
    count=$("$@" 2>&1 | grep -c "error" || true)
    echo "$name: $count errors"
    if [ "$count" -ne 0 ]; then
        "$@" 2>&1 | grep "error" | head -5
        status=1
    fi
}

# The C++ runtime files, memory.cpp from the patched tree.
check "memory.cpp" "${TOOLCHAIN}g++" -std=c++20 -fsyntax-only "${FLAGS[@]}" "$PROBE/tree/runtime/memory.cpp"
check "guest.cpp" "${TOOLCHAIN}g++" -std=c++20 -fsyntax-only "${FLAGS[@]}" "$PORT/runtime/guest.cpp"
# The C window table.
check "guest_windows.c" "${TOOLCHAIN}gcc" -std=gnu11 -fsyntax-only "${FLAGS[@]}" "$PROBE/guest_windows.c"
exit "$status"
