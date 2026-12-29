# D3.4 — Shader/constantes D3D9 (XDK)

Estado: mapeamento inicial (baseado em `d3d9_gl.cpp`).

## Contrato atual do `d3d9_gl` (real)
Uniform locations sintéticas (`glGetUniformLocation`):
- 0 `pixel_offset` (vec2)
- 1 `textured`, 2 `tcc`, 3 `tfx`, 4 `tex_alpha_scale`
- 5 `fog_enable`, 6 `fog_colour` (vec3)
- 7 `alpha_test`, 8 `alpha_ref`, 9 `alpha_keep_failing`
- 10 `tex_T0`, 11 `tex_T1`
- 100+ desconhecidos aceitos

Packing em constantes:
- VS c0 = pixel_offset.xy
- VS c4-c7 = world_matrix 4x4
- VS c8 = use_matrix flag
- PS c1 = (textured,tcc,tfx,tex_alpha_scale)
- PS c2 = (fog_enable,alpha_test,alpha_ref,alpha_keep_failing)
- PS c3 = fog_colour.rgb

Vértice: `POSITION0 float3`, `TEXCOORD0 float3`, `COLOR0 d3dcolor`, `TEXCOORD1 float1 (fog)`.

## Próximo
- Formalizar `direct360.hlsl` VS/PS alinhado a esse contrato.
- Definir build/empacotamento (shader binário offline ou fallback inline atual).
- Conectar seleção de shader/constantes ao caminho do renderer do port (D3.5).
