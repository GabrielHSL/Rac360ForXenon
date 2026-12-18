# ADR-012 · O renderer do mundo do M11 é o da cena do jogo, exercitado pelo harness sobre o soft GL

- **Status:** Aceito (2026-12-17)
- **Data:** 2026-12-17
- **Relacionado:** ADR-007, ADR-009, M11, P22, P23; `docs/10-arquitetura/RENDERER-360.md`

## Contexto

O replay em software do 360 desenha o caminho 2D do jogo (pacotes DIRECT do
GIF), mas não o 3D: a geometria do mundo sai da VU1 pelo XGKICK, que o replay
não executa, e o stream VIF1 capturado só tem `UNPACK`/`MPG`/`MSCAL` para ela.

O port tem dois caminhos de renderização do mundo:

- **Trilha A**, `port/renderer/world/*` (`WorldRenderer`, `TfragRenderer`,
  `TieRenderer`), alimentada por `WorldFrame`/`TfragDrawData`/`TieDrawData`;
- **Trilha B**, `port/scene/*` (`LevelScene`, `LayerRenderer`), alimentada por
  `scene::LevelData` e usada pelo frontend com janela (`use_level` em
  `frontend/world.cpp`).

A investigação de 2026-12-17 mostrou que a Trilha A não está ligada ao jogo: o
único construtor de `WorldContext` fora da biblioteca é o teste
`port/tests/world/gl_smoke.cpp`, e nada no jogo chama `set_frame()`. Quem o
jogo usa é a Trilha B, por camada (`Sky → Terrain → Ties → Shrubs → Mobys →
Animated`), intercalada com efeitos, sombras, líquidos e a HUD.

## Decisão

O M11 é fechado sobre o caminho que o jogo realmente executa (Trilha B), e não
reimplementando a Trilha A ao lado dele:

- O frontend é compilado no build do 360/harness e desenha pelo mesmo
  `openrac::gl` do replay, agora em software (`OPENRAC_SOFT_GL` no CMake do
  port). O harness roda o frontend real sobre o soft GL no PC (janela SDL
  headless), com os dados de nível exportados pelo extrator do OpenRAC.
- Os programas de shader da cena (sky, mesh, depth, sombras, iluminação,
  paleta) são implementados em `tools/port-build/src/gl360/soft_shader.cpp`
  por vez, guiados pela referência OpenGL (a mesma cena desenhada pelo backend
  GL real) e pelo frame em PPM do harness.
- A Trilha A (`openrac_renderer_world`) fica como reserva documentada: se o
  caminho da cena não cobrir um efeito, ele é comparado com o do GL real antes
  de qualquer substituição.

## Consequências

- A validação do M11 é frame a frame contra o build OpenGL no PC, com a mesma
  data (`--data`), o mesmo pad roteirizado e o mesmo número de ticks.
- Um shader ainda não implementado falha com mensagem (`Shader::build`), nunca
  desenha errado; o harness mostra o que falta a cada passo.
- O `default.xex` do console continua com o replay 2D para menus; o mundo entra
  nele quando o harness estiver fiel, sem mudar o interpretador GS.
- O export de níveis (~807 MB em `out/work/game-packages/.../port/pal`) é
  insumo de desenvolvimento: não é redistribuído nem versionado.
