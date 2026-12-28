# XDK D3D9 samples (console validation)

Built with `./tools/xdk-wine/run.sh --xdk "<XDK>" --sample <name>`.

| Sample | XEX | What it validates | Console result |
|---|---|---|---|
| `d3d9_probe` | `d3d9_probe.xex` | Raw D3D9 device + clear/present | PASS (1280x720 blue, log ok) |
| `d3d9_gl_smoke` | `d3d9_gl_smoke.xex` | openrac::gl over D3D9: clear + readback | PASS (`rgba=(255,0,0,255)`) |
| `d3d9_gl_textured_smoke` | `d3d9_gl_tex.xex` | direct-renderer GL contract: textured quad + readback | PASS (`rgba=(255,0,0,255)`) |
| `d3d9_gl_mesh_smoke` | `d3d9_gl_mesh.xex` | VBO/EBO + DrawElements + depth + 2 draws | PASS on console (center was green texel; test criterion fixed) |
| `d3d9_gl_scene_smoke` | `d3d9_gl_scene.xex` | C++03 multi-mesh scene (textured/untextured), direct contract | PASS on console (`rgba=(0,0,255,255)`) |

Notes:
- Readback uses `Resolve(RT0 -> D3DFMT_LIN_A8R8G8B8) + LockRect`; 360 big-endian bytes `[A,R,G,B]`.
- Textures use linear `D3DFMT_LIN_A8R8G8B8` for CPU-lockable upload.
- Backend source: `tools/port-build/src/gl360/d3d9_gl.{h,cpp}` (XDK C++03/VS2010).
