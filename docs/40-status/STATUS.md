# Status do desenvolvimento

Atualizado em: **2026-12-19**

## Handoff (retomar daqui)

- **Última sessão:** 2026-12-19 · Sessão 92 (P33/ADR-013: fatia (a) - o `vk_present` ligado
  ao replay, dono do display, desenhando o quadro como textura na swapchain; validada no
  console. P31 fechado no console. Patch 0003 regenerado).
- **Estado:** o port **roda no console** (memória de 32 bits, disco, nível, display,
  áudio, input) e o M8.2 (endianness) está no modelo A. No console, o replay desenha o 2D,
  os **filmes tocam** (agora com som, P29, a validar) e o XEX responde ao pad. O P31 (crash ao
  carregar o programa de nível) está **fechado**: o log do console mostra 1523 endereços
  globais relocados (o mesmo do PC) e nenhum fault. O desempenho do replay (P32) ainda não
  fecha o alvo de 16 ms / piso de 33 ms: a escala, que era a maior parcela fixa (43,7 ms no
  console), agora é feita pela GPU, e resta o desenho do PPE (picos de 50-152 ms). O presente
  na GPU (vulkan4xenon) rodou no console: o replay é dono do display.
- **Próximo passo exato:**
  1. **P33/ADR-013, prioridade**: a fatia (a) está feita e validada no console. A fatia (b)
     está em andamento: `tools/port-build/src/gl360/vk_gl.{h,cpp}` é o backend Vulkan de
     `openrac::gl`, com o GLSL compilado em runtime no PC (glslang) e o **DirectRenderer real
     desenhando por ele** (testes `vk_gl` e `direct_vk` PASS no host, `-DOPENRAC_VK_GL=ON`).
     No 360 o replay já rasteriza pelo `vk_gl`, com o glslang-xenon como compilador de GLSL
     do console, e o par de shaders do replay foi trazido ao subconjunto da xost (vertex e
     fragment passam no `xsc` do host): o `default.xex` (30.588.928 bytes) está na pasta do
     jogo para o teste. Falta compartilhar o dispositivo Vulkan com o `vk_present` (o quadro
     fica na GPU de ponta a ponta, sem o readback) e depois (c) o renderer da cena no mesmo
     backend.
  1b. **A próxima run: terminar as etapas 2 e 3 do mundo.** Etapa 2 (em andamento): o driver
     do mundo (`frontend/world.cpp` e `frontend/scene_frame.cpp`) já compila para o 360 com o
     stub do SDL (`tools/port-build/src/sdl360`); falta o ponto de entrada que chama a
     gravação do frame da cena a partir do `openrac_game_world_view` com um estado mínimo.
     Etapa 3: os shaders da cena (mesh, céu, sombras, paleta) no subconjunto da xost, pelo
     mesmo ciclo de depuração do par direto (`OPENRAC_VK_GL_DUMP` + `xsc` do host).
  2. **P32**: os números do console estão no log - desenho 0,2-0,5 ms na maioria dos frames,
     picos de 50/103/152 ms nos frames de muita rasterização (28k-110k fragmentos). O alvo é
     tirar o desenho do PPE (a fatia (b)).
  3. O que o console mostrou: filmes de abertura OK (4:3), telas de UI só com texto sobre fundo
     preto (o replay funde display e draw buffer: a picture aparece num frame só), distorções
     de alinhamento no 2D esticado (P30) e o mundo não desenhado (o replay 2D não processa a
     VU1/XGKICK; M11). Com o presente na GPU a tela seguiu a mesma.
  4. Simbolizar qualquer fault do console com
     `~/xsdk-gcc/bin/powerpc-xsdk-elf-addr2line -f -C -e /tmp/opencode/port-build-360b/openrac-rac1-pal 0x....`
  5. M11 (P26) no PC: falta a validação visual em nível (nível 2 carrega com
     `OPENRAC_DIRECT=1 --level 2 --no-card`, mas o primeiro frame do mundo leva minutos, ~1 a 7
     fps). Harness do PC: `--window`, `--data` na raiz do pacote, `--settings` rápido
     (`window_size = 640x360`, `render_scale = 25`, `msaa = 1`) e `OPENRAC_SHOT="300:<prefixo>"`;
     `OPENRAC_SOFT_GL_DEBUG=1` lista os programas usados e pulados e `OPENRAC_SOFT_GL_LAZY=1`
     deixa a corrida seguir; o pad roteirizado é `OPENRAC_SOFT_PAD="first-last:botão,..."`.
  6. P23: janela xsdk mínima (tamanho do display, swap pelo display, pad) com o frontend
     compilado no build do 360, isolando os usos de `SDL_Window*`.
- **Validação feita nesta máquina (sem console):** `test_soft_raster` (VMX x escalar bit a bit,
  incluindo alpha test, source scale, filtro, wrap e blends), `test_soft_gl` (incluindo o
  programa do céu, o stencil e as sombras) e `test_soft_vif` PASS; harness do replay com
  checksums iguais em `OPENRAC_VMX=0/1`; builds 360, replay, híbrido e PC linkando; `--check-levels` nos 21
  níveis; frame OpenGL do título capturado sob Xvfb; cena do título desenhada pelo harness em
  software. Sessão 79: build PC completo (437 arestas) e 27 testes PASS (`sky_chain` skipa:
  precisa dos dados do jogo); build 360 do jogo linkando com os conversores de endianness
  novos no caminho big-endian. Sessão 80: PPM do display do replay conferido em 16:9 e 4:3 no
  harness do PC (bilinear); o XEX de `87550f6` foi empacotado na pasta de jogo. Sessão 81: os
  cinco testes do caminho de 32 bits no host PASS (e `guest_split`/`memory_elf` no 64 bits);
  `python3 tools/test_elf2xex.py` 4 testes OK. Sessão 91: o crash do console reproduzido no PC
  com as leituras de código em big-endian simuladas (a mesma linha `789 functions and 0 global
  addresses relocated` e o mesmo `func_L00_00244AE0`); depois da correção,
  `runtime`/`expanded_memory`/`guest_split`/`ee_ops`/`memory_elf`/`rac3_program` PASS no 64 bits,
  os cinco do runtime PASS no modelo de janelas (`OPENRAC_32BIT=ON`), a corrida do nível 0 no
  harness sem crash, e o `0003-xsdk-host-gaps.patch` regenerado e conferido contra a árvore. 2ª
  rodada no console: a linha do programa de nível 0 foi de 0 para 1523 globais (igual ao PC);
  o crash seguinte (slot de frame gravado nativo) foi corrigido no hostgen - suíte de
  `port/tools/hostgen` com 535 testes e 0 falhas (5 erros de ambiente do `test_retail`), mais 2
  testes novos, `rac1-pal_call_abi`/`rac1-pal_host_table` PASS e o nível 0 no harness sem crash
  depois da mudança. A suíte completa do PC (`ctest`, 239 testes): 232 passam; os 7 que falham
  são de ambiente e já falhavam antes (`rac2_save`/`rac3_save` sem os dados dos jogos,
  `xcheck_tool` e o hostgen de `rac1-ntsc`/`rac1-jp` pelo decomp ausente - os symlinks apontam
  para o decomp PAL -, `env` com o DEBUGGING.md defasado, `mod_binding` com o hook_ids.json do
  launcher defasado, `editor_runtime_cutscenes`). `test_soft_scale` (a escala nova contra a
  antiga, todos os pixels iguais) e a medição 37,2 → 7,9 ms (4,7x) no PC. No console: o título
  de teste da vulkan4xenon passou 570 de 570 checagens. Suíte completa do PC (`ctest`, 239 testes): 232 passam; os 7 que falham são
  de ambiente e já falhavam antes desta sessão (`rac2_save`/`rac3_save` sem os dados dos jogos,
  `xcheck_tool` e o hostgen de `rac1-ntsc`/`rac1-jp` pelo decomp ausente - os symlinks apontam
  para o decomp PAL -, `env` com o DEBUGGING.md defasado, `mod_binding` com o hook_ids.json do
  launcher defasado, `editor_runtime_cutscenes`). Sessão 92: `openrac-rac1-pal` linka no PC e no
  360 com o presente na GPU; o harness do replay roda 600 frames (58/s); o `xsc` do host aceita
  os dois shaders do presente; o teste `vk_gl` (backend Vulkan de `openrac::gl`, `-DOPENRAC_VK_GL=ON`)
  PASS no lavapipe, o `direct_vk` (o DirectRenderer real sobre ele) PASS, e o `vk_gl.cpp` compila
  para `powerpc-xsdk-elf` contra a vulkan4xenon.
- **Bloqueio:** nenhum de build; os de semântica estão em P13/P21. O ganho do VMX no console
  segue sem medição (precisa de uma corrida com `OPENRAC_VMX=0`).
- **Ambiente:** Linux Mint 22.2 (Ubuntu 24.04), `remux-server`, 4 núcleos.
  Toolchain xsdk em `~/xsdk-gcc` (GCC 15.3.0); árvore do xsdk em
  `out/work/xsdk`; clone do xsdk em `/tmp/opencode/refs/xsdk`; decomp em
  `/tmp/opencode/refs/rac1-decomp`, ligada por symlink em `games/rac1/decomp` e
  `games/rac1/ntsc-decomp` (ignorados pelo git). Dados do port para o harness do M11 em
  `out/work/game-packages/OpenRAC - Ratchet & Clank (PAL)/port/pal` (21 níveis, ~807 MB,
  exportados da ISO do usuário; não versionados).
- **Builds:** PC em `/tmp/opencode/port-build`; 360 em
  `/tmp/opencode/port-build-360b`; harness do replay em `/tmp/opencode/port-build-soft`;
  harness do M11 em `/tmp/opencode/port-build-front-soft` (efêmeros: reconfigurar com
  `cmake -S port -B <dir> -G Ninja -DCMAKE_BUILD_TYPE=Release`; no 360 acrescentar
  `-DCMAKE_TOOLCHAIN_FILE=$PWD/out/work/xsdk/cmake/xsdk.cmake
  -DXSDK_TOOLCHAIN=$HOME/xsdk-gcc -DOPENRAC_PORT_WINDOW=OFF
  -DOPENRAC_ENHANCED_RENDERING=OFF -DOPENRAC_32BIT=ON
  "-DCMAKE_C_FLAGS=-I$PWD/tools/port-build/shim -include limits.h"
  "-DCMAKE_CXX_FLAGS=-I$PWD/tools/port-build/shim -include climits"`;
  no harness do replay: `-DOPENRAC_PORT_WINDOW=OFF -DOPENRAC_SOFT_REPLAY=ON
  -DOPENRAC_ENHANCED_RENDERING=OFF`; no harness do M11: `-DOPENRAC_PORT_WINDOW=ON
  -DOPENRAC_SOFT_GL=ON -DOPENRAC_ENHANCED_RENDERING=OFF -DOPENRAC_VULKAN=OFF`;
  os `-include` cobrem headers que a newlib do 360 não puxa sozinha).
- **Patches aplicados em `port/` agora (reverter quando não precisar):**
  `tools/port-build/patches/0001-skip-parity-with-one-decomp.patch`,
  `0002-allow-32bit-build.patch` e `0003-xsdk-host-gaps.patch`
  (`patch -R -p1 < ...`).
- **Referências:** clones em `/tmp/opencode/refs` (efêmeros): os do projeto e, para o caminho GPU,
  `vulkan4xenon` (`077b5e2`) e `glslang-xenon` (`d2f0018`), agora também no
  `tools/fetch-references.sh`.

## Resumo

O port do R&C1 roda no console RGH/JTAG pelo XEX do xsdk: o replay em software
desenha o 2D, toca os filmes e lê o pad; o runtime de 32 bits, o disco e o áudio
estão ligados. Os conversores de endianness por formato (M8.2) estão completos;
falta validar um nível no console. O M11 (mundo) está em andamento: no PC, o
harness do frontend sobre o soft GL desenha a cena do título e o soft GL já tem
o stencil e os programas das sombras; no console, o fundo 3D dos menus é o que
falta. As decisões vão do ADR-001 ao ADR-012.

## Marcos

| Marco | Status |
|---|---|
| M0 · Estrutura documental, referências e ambiente | Concluído |
| M1 · Fontes do jogo consolidadas | Concluído |
| M2 · Arquitetura aprovada | Concluído |
| M3 · Ingestão de ISO | Concluído (`tools/ingest_iso.py`) |
| M4 · Matching ISO ↔ decomp ↔ assets | Concluído (`data/discs.toml` + `tools/match_disc.py`) |
| M5 · Extração de assets e overlays | Em andamento (TOC mapeado e extraído cru; falta tipar os formatos) |
| M6 · Build de validação da decomp | Concluído (imagem idêntica ao retail) |
| M7 · Contrato de plataforma e runtime 360 | Concluído (contrato + PC/360 + teste no console) |
| M8 · Endianness e conversores | Em andamento (M8.1 e M8.2 implementados: memória do guest e conversores por formato; falta validar um nível no console, P13) |
| M9 · Float do PS2 | Em andamento (camada `ps2float` com testes x86; modelos documentados em `FLOAT-PS2.md`, comportamento do EE TBD; uso no port pendente) |
| M10 · Spike de renderização | Em andamento (caminho C escolhido; replay em software integrado ao build 360, filmes no display, sonda Xenos provada, presente na GPU pela vulkan4xenon validado no console) |
| M11 · Renderer do mundo | Em andamento (caminho fixado no ADR-012; dados de nível exportados e validados; harness `OPENRAC_SOFT_GL` montado; shaders da cena no soft GL são o que falta, P26) |
| M12–M20 | Não iniciados |

## Decisões aprovadas

- **ADR-001:** alvo `.xex` em console RGH/JTAG.
- **ADR-002:** referências somente-leitura + `SOURCES.md`.
- **ADR-003:** trilha de preparação (substituído pelo ADR-004).
- **ADR-004:** OpenRAC como upstream do jogo + trilha híbrida.
- **ADR-005:** saída por xsdk + `elf2xex.py` (XEX2 não assinado).
- **ADR-006:** modelo big-endian explícito.
- **ADR-007:** spike de renderização antes de escolher B ou C.
- **ADR-008:** licença do produto GPL-3.0.
- **ADR-009:** backend 360 implementa a interface `openrac::platform` do port.
- **ADR-010:** inteiro de 128 bits no 360: escalar opaco de 16 bytes (provisório).
- **ADR-011:** endianness modelo A (memória LE + swap por acesso).
- **ADR-012:** o M11 segue o renderer da cena do jogo (`LevelScene`), exercitado pelo harness sobre o soft GL.

## Escopo

- **Agora:** Ratchet & Clank 1 (PS2).
- **Depois:** R&C2 e R&C3 com o mesmo pipeline.

## Próximos passos

1. M7: contrato de plataforma (vídeo, áudio, input, filesystem, memória) e
   runtime 360 sobre o xsdk.
2. M5: extração crua do TOC quando o port precisar dos assets (P08).
3. P05: spike de renderização para escolher o caminho B ou C (ADR-007).
