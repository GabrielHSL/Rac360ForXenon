#!/usr/bin/env bash
# Restore the read-only reference clones at the pinned commits listed in
# docs/20-referencias/SOURCES.md.
#
# Usage: tools/fetch-references.sh [DEST_DIR]   (default: references)
set -euo pipefail

DEST="${1:-references}"
mkdir -p "$DEST"

# name|url|commit  -- keep in sync with SOURCES.md
SOURCES=(
  "libxenon|https://github.com/Free60Project/libxenon.git|6be28d945d6a26919ec451db62c2b23bda0cd6a4"
  "SDLx360|https://github.com/Wolf3s/SDLx360.git|5846d46ec72b2edc6fb8827346d466c7dbf5307b"
  "libSDLXenon|https://github.com/LibXenonProject/libSDLXenon.git|61c35d33e9982b916493f21376b8553ab4f1fc82"
  "x360-sdk|https://github.com/openpak/x360-sdk.git|b7a3f352402b76382911729f18c2c4100a34f639"
  "xsdk|https://github.com/xenosworks/xsdk.git|9e6de98f6b5d737bce0fecd2864edae94bdd2637"
  "OpenRAC|https://github.com/OpenRAC/OpenRAC.git|0b33c8e5b0a30ab638189afacdaeeaf3205c1b9f"
  "PS2Recomp|https://github.com/ran-j/PS2Recomp.git|a25c97a4284aab547cbf6f50758238c8cf4ac827"
  "psretrox|https://github.com/cualquiercosa327/psretrox.git|a7bd9384cf528bd2ee7da6f854e4f59f8829f086"
  "ps2-native-recomp|https://github.com/exoteric33/ps2-native-recomp.git|be847189167a1ea90966fb6f5b53a57278506bec"
  "bt3xbx|https://github.com/Lucas-Tito/bt3xbx.git|17bdd9cf6afcbe979ecdb3996430012a535b3c77"
  "rac1-decomp|https://github.com/OpenRAC/rac1-decomp.git|f911d6e4b9711071f0daaad95b4a04c2c8aa3c61"
  "rac2-decomp|https://github.com/OpenRAC/rac2-decomp.git|c1fb081688751afe993a2d6053631d5cc4573e1b"
  "rac3-decomp|https://git.openrac.dev/OpenRAC/rac3-decomp.git|d1b82739587f031717e8d2fe4e0f32014ff07bab"
  "vulkan4xenon|https://github.com/xenosworks/vulkan4xenon.git|077b5e2a6e1d2944922e1402c712b5e50bcc3740"
  "glslang-xenon|https://github.com/xenosworks/glslang-xenon.git|d2f00185cf5feaa449f6e15c1894fb232b2b6bcd"
)

for entry in "${SOURCES[@]}"; do
  IFS='|' read -r name url commit <<<"$entry"
  dir="$DEST/$name"
  if [ -d "$dir/.git" ]; then
    echo "== $name: checking out $commit"
    git -C "$dir" fetch --depth 1 origin "$commit"
    git -C "$dir" checkout -q "$commit"
  else
    echo "== $name: cloning $url"
    git clone --filter=blob:none --no-checkout "$url" "$dir"
    git -C "$dir" fetch --depth 1 origin "$commit"
    git -C "$dir" checkout -q "$commit"
  fi
done

echo "done: $DEST"
