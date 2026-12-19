# ADR-013 · O desenho do 360 vai para a GPU pela vulkan4xenon

- **Status:** Aceito (2026-12-19)
- **Data:** 2026-12-19
- **Relacionado:** ADR-007, ADR-009, ADR-012, P18, P32; `docs/10-arquitetura/RENDERER-360.md`

## Contexto

O renderer do port desenha por `openrac::gl`. No 360 esse contrato é executado
pelo OpenGL em software (`tools/port-build/src/gl360/soft_gl.cpp` e
`soft_raster.cpp`): todo o desenho é rasterizado pela PPE e a Xenos só faz o
scanout. O log do console mede o preço: desenho de 36 a 241 ms e escala para
1279x719 em ~90 a 124 ms por frame, contra o alvo do mantenedor de 16 ms
(60 fps) e o piso de 33 ms (30 fps) - P32. O PPE é in-order e não fecha esse
orçamento em software, e a redução da resolução interna foi recusada pela
qualidade.

O console tem a Xenos, e a comunidade já levou um jogo inteiro a ela sem o XDK
da Microsoft:

- **vulkan4xenon** (MIT): um subconjunto de Vulkan 1.0 sobre a camada GPU do
  xsdk, medido contra o D3D9 do console e com 40 das 47 linhas de paridade
  (`docs/PARITY.md`). Shaders SPIR-V são compilados para containers Xenos
  offline ou no próprio console pelo `xost` do xsdk, com cache.
- **glslang-xenon**: GLSL → SPIR-V rodando no 360.
- **Aurora** (encounter) + **aurora-xenon**: a camada de compatibilidade
  GameCube/Wii, com backend vulkan4xenon;
- **Dusklight-xenon**: o Twilight Princess reimplementado rodando no console a
  1280x720 com 4x MSAA a 27-30 fps, por Aurora → vulkan4xenon → xsdk → Xenos.

O D3D9 do 360 só existe pelo XDK oficial, que o projeto não usa (ADR-005).

## Decisão

O desenho do 360 sai do software e vai para a GPU pela **vulkan4xenon**:

- `openrac::gl` ganha uma implementação sobre Vulkan para o build do 360 (como
  o `soft_gl.cpp` é hoje), mantendo o `soft_gl` no PC como referência de
  correção dos testes.
- O GLSL que o renderer monta em tempo de execução é compilado no console pelo
  **glslang-xenon** para SPIR-V; a vulkan4xenon compila o SPIR-V para Xenos (via
  `xost`) na primeira vez e guarda no cache.
- O `soft_present` (escala e apresentação) também passa a usar a GPU, o que
  elimina a escala em software e as escritas espalhadas na memória
  write-combined do display.
- A primeira etapa é validar a pilha no console com o título de teste da
  vulkan4xenon (523 checagens) já construído contra o xsdk do projeto.

## Consequências

- O orçamento de 16 ms deixa de depender da PPE: a Xenos rasteriza e amostra
  texturas em hardware.
- Novas dependências de build (vulkan4xenon, glslang-xenon) e um backend novo
  a escrever e testar no console; o `soft_gl` continua como referência.
- O cache de shaders precisa de uma pasta no console para não recompilar a cada
  boot.

## Alternativas descartadas

- **Continuar só em software, otimizando**: a escala foi melhorada 4,7x, mas o
  desenho no PPE fica uma ordem de grandeza acima do orçamento (P32).
- **Baixar a resolução interna**: recusado pela qualidade.
- **Backend Xenos próprio com shaders pré-compilados**: o renderer monta as
  variantes de shader em tempo de execução; compilá-las todas offline é uma
  matriz grande e rígida, enquanto a vulkan4xenon compila o SPIR-V no console e
  cacheia.
- **D3D9 pelo XDK**: exige tooling da Microsoft, vetado pelo ADR-005.
