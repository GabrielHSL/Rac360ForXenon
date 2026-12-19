# Status do desenvolvimento

Atualizado em: **2026-12-19**

## Handoff (retomar daqui)

- **Última sessão:** 2026-12-19 · Sessão 91 (P31: causa do crash no console - leitura de código em big-endian - e correção; 2ª rodada no console confirmou e revelou o slot de frame do hostgen, corrigido).
- **Estado:** o port **roda no console** (memória de 32 bits, disco, nível, display,
  áudio, input) e o M8.2 (endianness) está no modelo A, com os conversores por
  formato completos na camada de assets (P13 aguarda a validação de um nível no
  console). No console, o replay desenha o 2D,
  os **filmes tocam** (player PSS do port no display do 360, sem som por enquanto) e o XEX
  responde ao pad. O display do replay mostra em **16:9** por padrão (preenche a tela 16:9; a
  câmera do mundo abre hor+) com **upscale bilinear**, e `OPENRAC_SOFT_ASPECT=4:3` volta ao
  aspecto antigo. No PC, o harness `OPENRAC_SOFT_GL` desenha a **cena inteira do título em
  software** (terreno, céu, ties, shrubs, atmosfera) graças ao clipping de near plane, ao
  instancing e ao offset dos índices corrigidos no soft GL. O soft GL agora tem **stencil**
  (teste, operações por face, máscara de escrita e clear) e os programas das sombras
  (`shadow volumes`, `shadow composite`); o VMX cobre os dois alvos quentes
  do rasterizador (fill e texturizado, com alpha test, source scale, filtro, wrap e blend
  padrão) com saída bit a bit igual ao escalar no PC e checksums iguais no console nos frames
  comparáveis antes dos filmes. O crash do P31 foi rastreado ao **byte order** das leituras
  de palavras do código de nível no host big-endian (correção no XEX de 2026-12-19).
- **Próximo passo exato:**
  1. **P31 - validar no console o XEX consolidado de 2026-12-19 15:03** (26.972.160 bytes, com
     tudo: byte order do programa de nível, slots de frame do hostgen, som dos filmes, o
     registro do memory card e a escala otimizada): a linha `level program 0` já mostrou 1523
     globais; o slot de frame do parâmetro agora é gravado em little-endian, então o crash em
     `func_L00_002D1168` não deve acontecer. Se cair de novo, o relatório traz o endereço
     acessado e os registradores (r1, r3, r4, r9, r10, r23-r26, r28, r31) e o log do caminho
     lento das janelas mostra o endereço recusado.
  2. **P32 - desempenho do replay**: alvo 16 ms (60 fps), piso 33 ms (30 fps). A escala caiu de
     ~124 ms para ~26 ms (4,7x medido no PC); falta o desenho (36-241 ms), que só fecha com
     resolução interna menor ou o caminho na Xenos.
  3. **P33/ADR-013 - desenho do 360 na GPU**: a pilha Vulkan já foi validada no console (570 de
     570 checagens, `out/work/console-logs/vulkanlog/default.log`) e o build do 360 já linka a
     `libvulkan4xenon.a` (`-DVULKAN4XENON_DIR`). Falta o backend: começar pela apresentação
     (escala em quad na GPU), depois o raster do replay, com o GLSL em runtime compilado pelo
     glslang-xenon e cache de shaders no console.
  2. Console, o que o XEX de 9bda93f mostrou (log em `out/work/console-logs/default.log`):
     filmes de abertura OK (4:3), telas de UI só com texto sobre fundo preto (o replay funde
     display e draw buffer: a picture aparece num frame só), leves distorções de alinhamento
     no 2D esticado (P30; `OPENRAC_SOFT_ASPECT=4:3` compara), e os filmes de personagem
     tocaram antes do crash. O passe das sombras em jogo não foi alcançado (P26).
  3. Se houver outro fault no console, simbolizar o IAR com
     `~/xsdk-gcc/bin/powerpc-xsdk-elf-addr2line -f -C -e /tmp/opencode/port-build-360b/openrac-rac1-pal 0x....`
  4. M11 (P26) no PC: o que resta é a validação visual em nível (no harness o nível 2
     carrega com `OPENRAC_DIRECT=1 --level 2 --no-card`, mas o primeiro frame do mundo
     leva minutos - ~1 a 7 fps): os depth programs passaram a ser reconhecidos e as
     variantes de probe já classificam como `mesh` nesta configuração. Harness do PC:
     `--window`, `--data` na raiz do pacote, `--settings` rápido (`window_size =
     640x360`, `render_scale = 25`, `msaa = 1`) e `OPENRAC_SHOT="300:<prefixo>"` para o
     PNG;
     `OPENRAC_SOFT_GL_DEBUG=1` lista os programas usados e pulados e `OPENRAC_SOFT_GL_LAZY=1`
     deixa a corrida seguir; o pad roteirizado é `OPENRAC_SOFT_PAD="first-last:botão,..."`
     e o X do harness precisa de `OPENRAC_SOFTWARE_GL=1` e `SDL_AUDIODRIVER=dummy` (DISPLAY
     do Xvfb). A referência OpenGL é o mesmo comando no build da janela
     (`/tmp/opencode/port-build`); o frame 300 do título bateu 2,8/255.
  5. P23: janela xsdk mínima (tamanho do display, swap pelo display, pad) com o frontend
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
  depois da mudança. Suíte completa do PC (`ctest`, 239 testes): 232 passam; os 7 que falham são
  de ambiente e já falhavam antes desta sessão (`rac2_save`/`rac3_save` sem os dados dos jogos,
  `xcheck_tool` e o hostgen de `rac1-ntsc`/`rac1-jp` pelo decomp ausente - os symlinks apontam
  para o decomp PAL -, `env` com o DEBUGGING.md defasado, `mod_binding` com o hook_ids.json do
  launcher defasado, `editor_runtime_cutscenes`).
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
- **Referências:** clones em `/tmp/opencode/refs` (efêmeros). Restaurar com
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
| M10 · Spike de renderização | Em andamento (caminho C escolhido; replay em software integrado ao build 360, filmes no display, sonda Xenos provada) |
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
