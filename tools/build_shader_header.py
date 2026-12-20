#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the Rac360ForXenon contributors
"""Builds a C++ header of embedded SPIR-V from GLSL sources.

The 360 build has no glslang on it: shaders are compiled here, on the host, and the SPIR-V words
are kept in a header that the code includes. vulkan4xenon compiles the SPIR-V to Xenos microcode
on the console (its xost), with its cache.

Each source (a .vert or .frag) becomes, in the header's namespace:

    inline constexpr char quad_vert_source[] = R"glsl(<the file>)glsl";
    inline constexpr std::uint32_t quad_vert[] = { ... };
    inline constexpr std::uint32_t QUAD_VERT_BYTES = <bytes>;

Usage: tools/build_shader_header.py --glslang PATH --output HEADER --namespace NS SOURCES...
"""

from __future__ import annotations

import argparse
import pathlib
import shutil
import subprocess
import tempfile

STAGES = {"vert": "vertex", "frag": "fragment"}


def compile_shader(glslang: str, source: pathlib.Path, target: pathlib.Path) -> None:
    subprocess.run(
        [glslang, "-V", "--target-env", "vulkan1.0", "-o", str(target), str(source)],
        check=True,
    )


def words(spirv: bytes) -> list[int]:
    if len(spirv) % 4 != 0:
        raise ValueError("SPIR-V is a whole number of 32-bit words")
    return [
        int.from_bytes(spirv[at : at + 4], "little") for at in range(0, len(spirv), 4)
    ]


def entry(source: pathlib.Path, spirv: bytes | None) -> list[str]:
    symbol = f"{source.stem}_{source.suffix.lstrip('.')}"
    upper = symbol.upper()
    text = source.read_text(encoding="utf-8")
    lines = [
        f"// {source.name}" + (f", {len(spirv)} bytes" if spirv is not None else ""),
        f"inline constexpr char {symbol}_source[] = R\"glsl({text})glsl\";",
    ]
    # A text-only header keeps the GLSL for a compiler that runs later (vk_gl's, from the
    # renderer's own text).
    if spirv is None:
        lines.append("")
        return lines
    lines.append(f"inline constexpr std::uint32_t {symbol}[] = {{")
    values = [f"0x{word:08X}u" for word in words(spirv)]
    for at in range(0, len(values), 6):
        lines.append("    " + ", ".join(values[at : at + 6]) + ",")
    lines.append("};")
    lines.append(f"inline constexpr std::uint32_t {upper}_BYTES = {len(spirv)};")
    lines.append("")
    return lines


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--glslang", default=shutil.which("glslang"), help="the glslang binary")
    parser.add_argument("--output", required=True, type=pathlib.Path)
    parser.add_argument("--namespace", required=True, help="the header's C++ namespace")
    parser.add_argument(
        "--text-only",
        action="store_true",
        help="keep only the GLSL text, for a shader a compiler at run time takes",
    )
    parser.add_argument("sources", nargs="+", type=pathlib.Path)
    args = parser.parse_args()
    if not args.glslang and not args.text_only:
        parser.error("no glslang: install glslang-tools or pass --glslang")

    lines = [
        "// SPDX-License-Identifier: GPL-3.0-or-later",
        "// Copyright (c) 2026 the Rac360ForXenon contributors",
        "//",
        "// SPIR-V of the GLSL beside this header, compiled by glslang (-V, Vulkan 1.0) with",
        "// tools/build_shader_header.py: do not edit, change the GLSL and regenerate.",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        f"namespace {args.namespace} {{",
        "",
    ]
    with tempfile.TemporaryDirectory() as folder:
        for source in args.sources:
            if source.suffix.lstrip(".") not in STAGES:
                parser.error(f"{source}: not a .vert or .frag")
            if args.text_only:
                lines += entry(source, None)
                continue
            target = pathlib.Path(folder) / f"{source.name}.spv"
            compile_shader(args.glslang, source, target)
            lines += entry(source, target.read_bytes())
    lines.append(f"}}  // namespace {args.namespace}")
    lines.append("")
    args.output.write_text("\n".join(lines), encoding="utf-8")
    print(f"wrote {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
