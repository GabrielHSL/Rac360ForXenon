# Reproducible environment for the official Xbox 360 XDK toolchain running under Wine.
#
# The XDK itself is proprietary and is NOT baked into this image. Mount it read-only
# at /xdk (and the VS2010/Windows SDK include folders if they are not inside /xdk).
# See README.md and tools/xdk-wine/run.sh.
#
# Build:
#   docker build -t rac360-xdk-wine tools/xdk-wine
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
ENV WINEDEBUG=-all
# Wine stores its prefix here; keep it inside the container unless the caller mounts one.
ENV WINEPREFIX=/wine

RUN dpkg --add-architecture i386 \
    && apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates \
        python3 \
        wine \
        wine32 \
        wine64 \
        winbind \
    && rm -rf /var/lib/apt/lists/*

# Pre-create a prefix so first-run wineboot cost is paid at image build time.
RUN wineboot -u || true

WORKDIR /src
ENTRYPOINT ["python3", "/src/tools/xdk-wine/build.py"]
