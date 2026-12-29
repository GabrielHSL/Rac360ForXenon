# D3.4 — Shader/constantes D3D9 (XDK)

Estado: mapeamento inicial (baseado em `d3d9_gl.cpp`).

## Contrato atual do `d3d9_gl`
`d3d9_gl.cpp` usa shaders fixos (VS/PS) e mapeia uniforms por "locations" sintéticas:
- `pixel_offset` (c0.xy)
- `fog_enable` (c1.x)
- `use_texture` (c2.x)
- `texture_tcc` (c3.x)
- `texture_tfx` (c4.x)
- `fog_colour` (c5.xyz)
- `alpha_test_method` (c6.x)
- `use_alpha_test` (c7.x)
- `alpha_test_ref` (c8.x)
- `discard_alpha_on_fail` (c9.x)
- `alpha_scale` (c10.x)
- `world_matrix` (c16..c19)

Atributos de vértice (decl atual): `POSITION0` (float3), `TEXCOORD0` (float3), `COLOR0` (float4).

## Próximo
- Formalizar HLSL fonte (VS/PS) equivalente ao microcode atual.
- Adicionar variantes/constantes para GS/draw_state (TCC/TFX/alpha test/fog/blend-related shader side).
- Conectar seleção de shader/constantes ao caminho do renderer do port (D3.5).
