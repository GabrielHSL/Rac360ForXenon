#!/usr/bin/env bash
# Run the official-XDK Wine build lane inside Docker.
#
# The XDK / VS2010 / Windows SDK are proprietary: supply them as local paths (they are
# mounted read-only and never copied into the repo/image).
#
# Usage:
#   export XDK=/path/to/XDK                    # contains bin/win32/cl.exe
#   export VS2010=/path/to/"Microsoft Visual Studio 10.0"   # optional, auto-detected near XDK
#   export WINSDK=/path/to/"Microsoft SDKs/Windows/v7.0A"   # optional
#   ./tools/xdk-wine/run.sh --sample d3d9_probe
#
# Or point XDK to a mounted Windows Program Files (x86) root as Omni360 does:
#   ./tools/xdk-wine/run.sh --xdk /xdk --sample d3d9_probe
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
IMAGE="${IMAGE:-rac360-xdk-wine}"

if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
  echo "building Docker image $IMAGE..."
  docker build -t "$IMAGE" "$ROOT/tools/xdk-wine"
fi

ARGS=(docker run --rm -v "$ROOT:/src" -w /src)

if [[ -n "${XDK:-}" ]]; then
  ARGS+=(-v "$XDK:/xdk:ro" -e XDK_DIR=/xdk)
fi
if [[ -n "${VS2010:-}" ]]; then
  ARGS+=(-v "$VS2010:/vs2010:ro")
fi
if [[ -n "${WINSDK:-}" ]]; then
  ARGS+=(-v "$WINSDK:/winsdk:ro")
fi

# Forward common locations when they exist on the host (mounted Windows drive).
for p in /media /mnt; do
  if [[ -d "$p" ]]; then
    ARGS+=(-v "$p:$p:ro")
  fi
done

# Mount XDK compat shims (VS2010/XDK CRT gaps) when present.
COMPAT_DIR="$ROOT/tools/xdk-wine/compat"
if [[ -d "$COMPAT_DIR" ]]; then
  ARGS+=(-v "$COMPAT_DIR:/xdk-compat:ro")
fi

ARGS+=("$IMAGE" "$@")
echo "+ ${ARGS[*]}"
exec "${ARGS[@]}"
