# Status do desenvolvimento

Atualizado em: **2026-12-17**

## Handoff (retomar daqui)

- **Última sessão:** 2026-12-17 · Sessão 76 (M11: caminho do mundo, dados de nível e VMX).
- **Estado:** o port **roda no console** (memória de 32 bits, disco, nível, display,
  áudio, input) e o M8.2 (endianness) está implementado no modelo A. O replay em software
  desenha o 2D do jogo no console. O M11 foi encaminhado: o mundo do jogo vem da trilha da
  cena (`LevelScene`, ADR-012), os dados dos 21 níveis foram exportados e validados, a
  referência OpenGL do título roda no PC, e o harness `OPENRAC_SOFT_GL` compila o frontend
  real sobre o soft GL. O VMX existe para os dois alvos quentes do rasterizador, com a mesma
  saída do escalar.
- **Próximo passo exato:** M11 - rodar o harness `OPENRAC_SOFT_GL` no PC
  (`OPENRAC_SOFT_GL_LAZY=1 OPENRAC_SOFT_GL_DUMP=<prefixo>` sob Xvfb) e implementar os shaders
  da cena no `soft_shader.cpp` um a um (P26), comparando o PPM do harness com o frame do build
  OpenGL (`--window`, mesmo `--data`, mesmo pad roteirizado). O céu (`sky.vert`/`sky.frag`) já
  está implementado e testado. No console, validar o XEX novo com `OPENRAC_VMX=0` e `=1`
  (mesmo checksum, tempos do log) e o menu do card (~137 mil fragmentos esperados).
  Se houver fault, simbolizar o IAR com
  `~/xsdk-gcc/bin/powerpc-xsdk-elf-addr2line -f -C -e /tmp/opencode/port-build-360b/openrac-rac1-pal 0x....`
- **Validação feita nesta máquina (sem console):** `test_soft_raster` (incluindo VMX x escalar
  bit a bit), `test_soft_gl` (incluindo o programa do céu) e `test_soft_vif` PASS; harness do
  replay com checksums iguais em `OPENRAC_VMX=0/1`; build 360 linkando; `--check-levels` nos 21
  níveis ("all 21 levels can be drawn"); frame OpenGL do título capturado sob Xvfb.
- **Bloqueio:** nenhum de build; os de semântica estão em P13/P21.
- **Ambiente:** Linux Mint 22.2 (Ubuntu 24.04), `remux-server`, 4 núcleos.
  Toolchain xsdk em `~/xsdk-gcc` (GCC 15.3.0); árvore do xsdk em
  `out/work/xsdk`; clone do xsdk em `/tmp/opencode/refs/xsdk`; decomp em
  `/tmp/opencode/refs/rac1-decomp`, ligada por symlink em `games/rac1/decomp` e
  `games/rac1/ntsc-decomp` (ignorados pelo git).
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

Fase 0 concluída: base de referências (S01–S25), ADR-001 a ADR-008 aprovados,
escopo travado em **Ratchet & Clank 1** e host definido. Nenhum código de
pipeline implementado ainda.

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
| M8 · Endianness e conversores | Em andamento (M8.1: memória do guest; M8.2: conversores por formato — o port já linka no 360, ver ADR-010 e P13) |
| M9 · Float do PS2 | Em andamento (camada `ps2float` com testes x86; uso no port pendente) |
| M10 · Spike de renderização | Em andamento (caminho C escolhido; replay em software integrado ao build 360, sonda Xenos provada) |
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
