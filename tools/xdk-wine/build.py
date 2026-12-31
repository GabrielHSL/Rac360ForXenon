#!/usr/bin/env python3
"""Build Xbox 360 XDK targets on Linux with Wine + the official Microsoft XDK.

Modeled on Omni360/tools/build_linux.py (same project family: XDK cl/link/lib/imagexex
running under Wine). The XDK is proprietary and must be supplied by the user; this
script only reads it from a mounted path.

What this gives us over the free xsdk/libxenon lane: real XDK headers/libs (D3D9,
XAudio2, XInput, xgraphics, ...), so a Direct3D renderer can be built natively.

Usage (inside the Docker image, see run.sh):
    python3 tools/xdk-wine/build.py --xdk /xdk --sample d3d9_probe

    --xdk       folder containing bin/win32/cl.exe (or set XDK_DIR)
    --vs        folder containing VC/include (VS2010); auto-detected next to --xdk
    --winsdk    folder containing Include/ (Windows SDK 7.0A); auto-detected next to --xdk
    --sample    sample to build (default: d3d9_probe) from tools/xdk-wine/samples/<name>/
    --out       output directory (default: build-xdk-wine/<sample>)
    --clean     delete output directory first

Requirements: wine + ntlm_auth (winbind) on PATH. The XDK linker talks to its PDB
server over RPC and fails authentication without ntlm_auth. We also patch the
MSPDBXX.DLL version-check exports in a local shim copy (Wine RPC quirk), exactly as
Omni360 does.
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SAMPLES = Path(__file__).resolve().parent / "samples"


def win(path):
    """Linux absolute path -> Wine Z: path."""
    return "Z:" + str(Path(path).resolve()).replace("/", "\\")


def find_xdk(arg):
    candidates = []
    if arg:
        candidates.append(Path(arg))
    if os.environ.get("XDK_DIR"):
        candidates.append(Path(os.environ["XDK_DIR"]))
    for base in ("/media", "/mnt", "/"):
        if base == "/":
            candidates += [Path("/xdk"), Path("/opt/xdk")]
            continue
        candidates += sorted(Path(base).glob("*/Program Files (x86)"))
        candidates += sorted(Path(base).glob("*/*/Program Files (x86)"))
        candidates += sorted(Path(base).glob("*/Microsoft Xbox 360 SDK"))
        candidates += sorted(Path(base).glob("*/*/Microsoft Xbox 360 SDK"))
    for c in candidates:
        if c and (c / "bin" / "win32" / "imagexex.exe").exists():
            return c
    raise SystemExit(
        "XDK not found. Mount/provide the official XDK and pass --xdk <path> "
        "(the folder containing bin/win32/cl.exe)."
    )


def find_sibling(xdk, name, arg=None):
    """VS2010 / Windows SDK may sit inside the XDK folder (flattened install) or next to it."""
    if arg:
        p = Path(arg)
        if p.exists():
            return p
    for c in (xdk / name, xdk.parent / name):
        if c.exists():
            return c
    return xdk / name


def patch_mspdb(dll_path):
    """The XDK linker validates MSPDBXX.DLL through a PDB-server RPC handshake that
    fails under Wine. On our local shim copy, point the four Query/Validate version
    exports straight at their success paths. No-op if the bytes don't match.
    (Ported from Omni360/tools/build_linux.py.)"""
    data = bytearray(dll_path.read_bytes())
    e = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, e + 6)[0]
    optsize = struct.unpack_from("<H", data, e + 20)[0]
    opt = e + 24
    secs = []
    for i in range(nsec):
        o = opt + optsize + i * 40
        vs, va, rs, rp = struct.unpack_from("<IIII", data, o + 8)
        secs.append((va, vs, rp, rs))

    def r2o(r):
        for va, vs, rp, rs in secs:
            if va <= r < va + max(vs, rs):
                return rp + (r - va)
        raise ValueError(hex(r))

    # (entry RVA, success-path RVA) in mspdbXX.dll from XDK 21256.
    for src, dst in ((0xF505, 0xC429), (0xF51F, 0xF534), (0xF4CF, 0xF4E4), (0xF4EA, 0xF4FF)):
        off = r2o(src)
        if data[off:off + 2] != b"\x33\xc0":  # xor eax,eax — expected prologue
            print(f"warning: {dll_path.name} doesn't match expected bytes at {src:#x}, not patching")
            return
        data[off:off + 5] = b"\xe9" + struct.pack("<i", dst - (src + 5))
    dll_path.write_bytes(data)


def make_shim(xdk, build_dir):
    shim = build_dir / "xdk-shim"
    if (shim / "link.exe").exists():
        return shim
    # Copy the whole bin/win32: link/lib load many sibling DLLs.
    shutil.copytree(xdk / "bin" / "win32", shim, dirs_exist_ok=True)
    # The installer normally renames XX -> 100; do it in the shim.
    for xx, num in (("mspdbXX.dll", "MSPDB100.DLL"), ("msobjXX.dll", "MSOBJ100.DLL")):
        if (shim / xx).exists():
            shutil.copy2(shim / xx, shim / num)
    if (shim / "mspdbXX.dll").exists():
        patch_mspdb(shim / "mspdbXX.dll")
        shutil.copy2(shim / "mspdbXX.dll", shim / "MSPDB100.DLL")
    return shim


class Builder:
    def __init__(self, xdk, vs, sdk, build_dir):
        self.xdk = xdk
        self.vs = vs
        self.sdk = sdk
        self.build_dir = build_dir
        self.shim = make_shim(xdk, build_dir)
        self.force_include = xdk / "include" / "xbox" / "xbox_intellisense_platform.h"
        self.env_base = dict(os.environ)
        self.env_base["WINEDEBUG"] = "-all"
        self.env_base.setdefault("_MSPDBSRV_ENDPOINT_", "rac360xdk")
        include = []
        # Optional compat headers (e.g. fake cmath for XDK CRT gaps)
        compat = Path("/xdk-compat")
        if compat.exists():
            include.append(compat)
        include.append(xdk / "include" / "xbox")
        if (vs / "VC" / "include").exists():
            include.append(vs / "VC" / "include")
        elif (vs / "include").exists():
            include.append(vs / "include")
        if (sdk / "Include").exists():
            include.append(sdk / "Include")
        self.env_cl = dict(self.env_base, INCLUDE=";".join(win(p) for p in include))
        self.env_link = dict(self.env_base, LIB=win(xdk / "lib" / "xbox"))

    def run(self, exe, args, env, label, timeout=900):
        r = subprocess.run(["wine", str(exe), *args], env=env,
                           capture_output=True, text=True, timeout=timeout)
        if r.returncode != 0:
            sys.stderr.write(f"\nFAILED: {label}\n{r.stdout[-4000:]}{r.stderr[-2000:]}\n")
            raise SystemExit(1)
        return r.stdout

    def compile(self, sources, out_dir, defines=(), includes=()):
        out_dir.mkdir(parents=True, exist_ok=True)
        objs = []
        for src in sources:
            src = Path(src)
            obj = out_dir / (src.stem + ".obj")
            args = [
                "-nologo", "-c", "-O2", "-Ot", "-GF", "-MT", "-EHsc", "-W3",
                "-D_XBOX", "-DNOMINMAX",
            ]
            for d in defines:
                args.append(f"-D{d}")
            # Prefer /xdk-compat for host-side compat shims (e.g. constexpr in gl.h)
            compat = Path("/xdk-compat")
            if compat.exists():
                args.append(f"-I{win(compat)}")
            for inc in includes:
                args.append(f"-I{win(inc)}")
            if self.force_include.exists():
                args += [f"-FI{win(self.force_include)}"]
            args += [f"-Fo{win(obj)}", win(src)]
            print(f"[cc] {src.name}")
            self.run(self.xdk / "bin" / "win32" / "cl.exe", args, self.env_cl, f"compile {src.name}")
            objs.append(obj)
        return objs

    def link(self, out_exe, objs, libs=(), extra=()):
        args = ["-nologo", "-out:" + win(out_exe)]
        args.extend(extra)
        args.extend(win(o) for o in objs)
        args.extend(libs)
        print(f"[link] {out_exe.name}")
        self.run(self.shim / "link.exe", args, self.env_link, f"link {out_exe.name}")

    def imagexex(self, out_xex, exe, config=None, extra=()):
        args = ["-nologo", f"-out:{win(out_xex)}"]
        if config:
            args.append(f"-config:{win(config)}")
        args.extend(extra)
        args.append(win(exe))
        print(f"[imagexex] {out_xex.name}")
        self.run(self.xdk / "bin" / "win32" / "imagexex.exe", args, self.env_base, f"imagexex {out_xex.name}")


def build_d3d9_probe(builder, sample_dir, out_dir):
    src = sample_dir / "main.cpp"
    if not src.exists():
        raise SystemExit(f"sample source not found: {src}")
    objs = builder.compile([src], out_dir / "obj", defines=["NDEBUG"], includes=[sample_dir])
    exe = out_dir / "d3d9_probe.exe"
    libs = [
        "xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib",
        "xboxkrnl.lib", "xnet.lib",
    ]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_probe.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F520002", "-nologo"])
    return out_dir / "d3d9_probe.xex"


def build_d3d9_gl_smoke(builder, sample_dir, out_dir):
    # Build the D3D9-backed openrac::gl smoke test (DirectX renderer lane bring-up).
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    sources = [
        gl360 / "d3d9_gl.cpp",
        gl360 / "test_direct_d3d9.cpp",
    ]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [
        sample_dir,
        ROOT / "port",
        ROOT / "port" / "renderer" / "gl",
        gl360,
    ]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "d3d9_gl_smoke.exe"
    libs = [
        "xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib",
        "xboxkrnl.lib", "xnet.lib",
    ]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_gl_smoke.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F520003", "-nologo"])
    return out_dir / "d3d9_gl_smoke.xex"


def build_d3d9_gl_textured_smoke(builder, sample_dir, out_dir):
    # Textured-quad smoke for the D3D9-backed openrac::gl path.
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    sources = [
        gl360 / "d3d9_gl.cpp",
        gl360 / "test_direct_d3d9_textured.cpp",
    ]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [
        sample_dir,
        ROOT / "port",
        ROOT / "port" / "renderer" / "gl",
        gl360,
    ]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "d3d9_gl_tex.exe"
    libs = [
        "xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib",
        "xboxkrnl.lib", "xnet.lib",
    ]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_gl_tex.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F520004", "-nologo"])
    return out_dir / "d3d9_gl_tex.xex"


def build_d3d9_gl_mesh_smoke(builder, sample_dir, out_dir):
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    sources = [gl360 / "d3d9_gl.cpp", gl360 / "test_direct_d3d9_mesh.cpp"]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [sample_dir, ROOT / "port", ROOT / "port" / "renderer" / "gl", gl360]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "d3d9_gl_mesh.exe"
    libs = ["xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib", "xboxkrnl.lib", "xnet.lib", "xinput2.lib", "xaudio2.lib", "xmcore.lib"]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_gl_mesh.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F520005", "-nologo"])
    return out_dir / "d3d9_gl_mesh.xex"


def build_d3d9_gl_scene_smoke(builder, sample_dir, out_dir):
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    sources = [gl360 / "d3d9_gl.cpp", gl360 / "test_direct_d3d9_scene.cpp"]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [sample_dir, ROOT / "port", ROOT / "port" / "renderer" / "gl", gl360]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "d3d9_gl_scene.exe"
    libs = ["xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib", "xboxkrnl.lib", "xnet.lib", "xinput2.lib", "xaudio2.lib", "xmcore.lib"]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_gl_scene.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F520006", "-nologo"])
    return out_dir / "d3d9_gl_scene.xex"


def build_d3d9_gl_levelmesh(builder, sample_dir, out_dir):
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    sources = [gl360 / "d3d9_gl.cpp", gl360 / "test_direct_d3d9_levelmesh.cpp"]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [sample_dir, ROOT / "port", ROOT / "port" / "renderer" / "gl", gl360]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "d3d9_gl_levelmesh.exe"
    libs = ["xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib", "xboxkrnl.lib", "xnet.lib", "xinput2.lib", "xaudio2.lib", "xmcore.lib"]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_gl_levelmesh.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F520007", "-nologo"])
    return out_dir / "d3d9_gl_levelmesh.xex"


def build_d3d9_gl_levelmany(builder, sample_dir, out_dir):
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    sources = [gl360 / "d3d9_gl.cpp", gl360 / "test_direct_d3d9_levelmany.cpp"]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [sample_dir, ROOT / "port", ROOT / "port" / "renderer" / "gl", gl360]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "d3d9_gl_levelmany.exe"
    libs = ["xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib", "xboxkrnl.lib", "xnet.lib", "xinput2.lib", "xaudio2.lib", "xmcore.lib"]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_gl_levelmany.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F520008", "-nologo"])
    return out_dir / "d3d9_gl_levelmany.xex"


def find_cgltf():
    # cgltf is a single-header dep fetched by cmake; prefer local copy, then build dirs.
    candidates = [
        ROOT / "tools" / "port-build" / "src" / "gl360" / "cgltf.h",
        ROOT / "out" / "work" / "cgltf-src" / "cgltf.h",
        Path("/tmp/opencode/port-build-360b/_deps/cgltf-src/cgltf.h"),
        Path("/tmp/opencode/port-build/_deps/cgltf-src/cgltf.h"),
    ]
    for c in candidates:
        if c.exists():
            return c.parent
    # fallback: search shallow
    for base in [Path("/tmp/opencode"), ROOT / "out", ROOT / "tools"]:
        if base.exists():
            for p in base.rglob("cgltf.h"):
                return p.parent
    raise SystemExit("cgltf.h not found (need cmake build deps or cgltf-src)")


def build_openrac_d3d9(builder, sample_dir, out_dir):
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    cgltf = find_cgltf()
    sources = [
        gl360 / "d3d9_gl.cpp",
        gl360 / "gltf_load_360.cpp",
        gl360 / "xdk_fs.cpp",
        gl360 / "xdk_file_360.cpp",
        gl360 / "xdk_log.cpp",
        gl360 / "xdk_texture.cpp",
        gl360 / "xdk_placements.cpp",
        gl360 / "xdk_font.cpp",
        gl360 / "xdk_time.cpp",
        gl360 / "xdk_input.cpp",
        gl360 / "xdk_audio.cpp",
        gl360 / "xdk_video.cpp",
        gl360 / "xdk_audio_bridge.cpp",
        gl360 / "xdk_file_io.cpp",
        gl360 / "gs_state_360.cpp",
        gl360 / "xdk_draw_bridge.cpp",
        gl360 / "xdk_platform.cpp",
        gl360 / "xdk_guest_mem.cpp",
        gl360 / "xdk_disc_io.cpp",
        gl360 / "xdk_decomp_hw.cpp",
        gl360 / "xdk_decomp_bridge.cpp",
        gl360 / "xdk_menu_draw.cpp",
        gl360 / "xdk_textdb.cpp",
        gl360 / "xdk_game_host.cpp",
        gl360 / "xdk_level_scene.cpp",
        gl360 / "xdk_movie.cpp",
        gl360 / "movie360" / "pss_demux.cpp",
        gl360 / "xdk_app" / "app.cpp",
        gl360 / "xdk_app" / "main.cpp",
    ]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [sample_dir, ROOT / "port", ROOT / "port" / "renderer" / "gl", gl360, gl360 / "movie360", gl360 / "xdk_app", cgltf]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "openrac_d3d9.exe"
    libs = ["xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib", "xboxkrnl.lib", "xnet.lib", "xinput2.lib", "xaudio2.lib", "xmcore.lib"]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "default_d3d9.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F520001", "-nologo"])
    return out_dir / "default_d3d9.xex"


def build_d3d9_gl_level00viewer(builder, sample_dir, out_dir):
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    cgltf = find_cgltf()
    sources = [gl360 / "d3d9_gl.cpp", gl360 / "gltf_load_360.cpp",
        gl360 / "xdk_fs.cpp", gl360 / "xdk_file_360.cpp",
        gl360 / "xdk_fs.cpp",
        gl360 / "xdk_log.cpp", gl360 / "test_direct_d3d9_level00viewer.cpp"]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [sample_dir, ROOT / "port", ROOT / "port" / "renderer" / "gl", gl360, cgltf]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "d3d9_gl_level00viewer.exe"
    libs = ["xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib", "xboxkrnl.lib", "xnet.lib", "xinput2.lib", "xaudio2.lib", "xmcore.lib"]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_gl_level00viewer.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F52000B", "-nologo"])
    return out_dir / "d3d9_gl_level00viewer.xex"


def build_d3d9_gl_level00frame(builder, sample_dir, out_dir):
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    cgltf = find_cgltf()
    sources = [gl360 / "d3d9_gl.cpp", gl360 / "gltf_load_360.cpp",
        gl360 / "xdk_fs.cpp", gl360 / "test_direct_d3d9_level00frame.cpp"]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [sample_dir, ROOT / "port", ROOT / "port" / "renderer" / "gl", gl360, cgltf]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "d3d9_gl_level00.exe"
    libs = ["xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib", "xboxkrnl.lib", "xnet.lib", "xinput2.lib", "xaudio2.lib", "xmcore.lib"]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_gl_level00.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F52000A", "-nologo"])
    return out_dir / "d3d9_gl_level00.xex"


def build_d3d9_gl_worldframe(builder, sample_dir, out_dir):
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    cgltf = find_cgltf()
    sources = [gl360 / "d3d9_gl.cpp", gl360 / "gltf_load_360.cpp",
        gl360 / "xdk_fs.cpp", gl360 / "test_direct_d3d9_worldframe.cpp"]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [sample_dir, ROOT / "port", ROOT / "port" / "renderer" / "gl", gl360, cgltf]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "d3d9_gl_worldframe.exe"
    libs = ["xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib", "xboxkrnl.lib", "xnet.lib", "xinput2.lib", "xaudio2.lib", "xmcore.lib"]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_gl_worldframe.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F520009", "-nologo"])
    return out_dir / "d3d9_gl_worldframe.xex"


def build_d3d9_gl_levelscene(builder, sample_dir, out_dir):
    gl360 = ROOT / "tools" / "port-build" / "src" / "gl360"
    cgltf = find_cgltf()
    sources = [gl360 / "d3d9_gl.cpp", gl360 / "gltf_load_360.cpp",
        gl360 / "xdk_fs.cpp", gl360 / "xdk_file_360.cpp",
        gl360 / "xdk_fs.cpp",
        gl360 / "xdk_log.cpp", gl360 / "xdk_texture.cpp", gl360 / "gs_state_360.cpp", gl360 / "xdk_draw_bridge.cpp", gl360 / "xdk_scene_draw.cpp", gl360 / "test_direct_d3d9_levelscene.cpp"]
    for src in sources:
        if not src.exists():
            raise SystemExit(f"source not found: {src}")
    includes = [sample_dir, ROOT / "port", ROOT / "port" / "renderer" / "gl", gl360, cgltf]
    objs = builder.compile(sources, out_dir / "obj", defines=["NDEBUG"], includes=includes)
    exe = out_dir / "d3d9_gl_levelscene.exe"
    libs = ["xapilib.lib", "d3d9.lib", "d3dx9.lib", "xgraphics.lib", "xboxkrnl.lib", "xnet.lib"]
    builder.link(exe, objs, libs=libs)
    config = sample_dir / "xex.xml"
    builder.imagexex(out_dir / "d3d9_gl_levelscene.xex", exe, config=config if config.exists() else None,
                     extra=["-titleid:0x4F52000C", "-nologo"])
    return out_dir / "d3d9_gl_levelscene.xex"


SAMPLES_BUILD = {
    "d3d9_probe": build_d3d9_probe,
    "d3d9_gl_smoke": build_d3d9_gl_smoke,
    "d3d9_gl_textured_smoke": build_d3d9_gl_textured_smoke,
    "d3d9_gl_mesh_smoke": build_d3d9_gl_mesh_smoke,
    "d3d9_gl_scene_smoke": build_d3d9_gl_scene_smoke,
    "d3d9_gl_levelmesh": build_d3d9_gl_levelmesh,
    "d3d9_gl_levelmany": build_d3d9_gl_levelmany,
    "d3d9_gl_worldframe": build_d3d9_gl_worldframe,
    "d3d9_gl_level00frame": build_d3d9_gl_level00frame,
    "d3d9_gl_level00viewer": build_d3d9_gl_level00viewer,
    "d3d9_gl_levelscene": build_d3d9_gl_levelscene,
    "openrac_d3d9": build_openrac_d3d9,
}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--xdk", help="path to the official XDK folder (contains bin/win32/cl.exe)")
    ap.add_argument("--vs", help="path to Visual Studio 2010 root (contains VC/include)")
    ap.add_argument("--winsdk", help="path to Windows SDK 7.0A root (contains Include/)")
    ap.add_argument("--sample", default="d3d9_probe", choices=sorted(SAMPLES_BUILD.keys()))
    ap.add_argument("--out", help="output directory (default: build-xdk-wine/<sample>)")
    ap.add_argument("--clean", action="store_true")
    args = ap.parse_args()

    if not shutil.which("ntlm_auth") and not os.environ.get("NTLM_AUTH_DIR"):
        print("warning: ntlm_auth not on PATH — XDK linker/PDB RPC may fail. "
              "Install winbind (apt install winbind).", file=sys.stderr)

    xdk = find_xdk(args.xdk)
    vs = find_sibling(xdk, "Microsoft Visual Studio 10.0", args.vs)
    sdk = find_sibling(xdk, "Microsoft SDKs", args.winsdk)
    if (sdk / "Windows" / "v7.0A").exists():
        sdk = sdk / "Windows" / "v7.0A"
    print(f"XDK: {xdk}")
    print(f"VS:  {vs}")
    print(f"SDK: {sdk}")

    sample_dir = SAMPLES / args.sample
    out_dir = Path(args.out) if args.out else (ROOT / "build-xdk-wine" / args.sample)
    if args.clean and out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    builder = Builder(xdk, vs, sdk, out_dir)
    xex = SAMPLES_BUILD[args.sample](builder, sample_dir, out_dir)
    print(f"done: {xex}")


if __name__ == "__main__":
    main()
