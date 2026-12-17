# Status do desenvolvimento

Atualizado em: **2026-12-17**

## Handoff (retomar daqui)

- **Última sessão:** 2026-12-17 · Sessão 75 (painéis off-screen e resolução interna do replay).
- **Estado:** o port **roda no console** (memória de 32 bits, disco, nível, display,
  áudio, input) e o M8.2 (endianness) está implementado no modelo A. O replay em software
  desenha o 2D do jogo no console: texto legal, "Press Start" e o menu sim/não com os ícones
  dos botões respondem ao pad. As pictures nativas (boot, fundos) foram implementadas e o
  frame é medido (desenho × escala) no log. O frame ainda está lento.
- **Próximo passo exato:** o prompt da próxima sessão está em
  `docs/40-status/PROMPT-PROXIMA-SESSAO.md` (testar o log do último XEX e fechar o M11 + VMX).
  Em resumo: M11 - o renderer do mundo. O replay 2D chegou ao seu limite (a tela
  de título depois do save é 3D e fica preta). O harness no PC (`OPENRAC_SOFT_REPLAY=ON`,
  `OPENRAC_SOFT_PAD` para navegar, frames em PPM) reproduz o fluxo do console e é onde validar.
  Para o 3D há dois caminhos: portar os world renderers do port para o GL em software (lento,
  mas de referência) ou retomar a Xenos (parked). O menu do card já caiu de ~27 ms para ~10 ms
  no PC (painéis off-screen em 512 e desenho a 3/4); o corte seguinte é vetorização VMX. Se houver fault, simbolizar o IAR com
  `~/xsdk-gcc/bin/powerpc-xsdk-elf-addr2line -f -C -e /tmp/opencode/port-build-360b/openrac-rac1-pal 0x....`
  Depois: comparar o frame do replay com o build OpenGL no PC e seguir para a Xenos como
  otimização (sonda e shaders já provados).
- **Validação feita nesta máquina (sem console):** `test_soft_gl` e `test_direct_soft` no PC
  (PASS, incluindo a boot picture), um dump VIF real de 2,9 MB consumido pelo filtro sem erro,
  build 360 de `openrac-rac1-pal` linkando, e os 5 testes do runtime no PC
  (`runtime`, `expanded_memory`, `guest_split`, `ee_ops`, `memory_elf`) passando.
- **Bloqueio:** nenhum de build; os de semântica estão em P13/P21.
- **Ambiente:** Linux Mint 22.2 (Ubuntu 24.04), `remux-server`, 4 núcleos.
  Toolchain xsdk em `~/xsdk-gcc` (GCC 15.3.0); árvore do xsdk em
  `out/work/xsdk`; clone do xsdk em `/tmp/opencode/refs/xsdk`; decomp em
  `/tmp/opencode/refs/rac1-decomp`, ligada por symlink em `games/rac1/decomp` e
  `games/rac1/ntsc-decomp` (ignorados pelo git).
- **Builds:** PC em `/tmp/opencode/port-build`; 360 em
  `/tmp/opencode/port-build-360b` (efêmeros: reconfigurar com
  `cmake -S port -B <dir> -G Ninja -DCMAKE_BUILD_TYPE=Release`; no 360 acrescentar
  `-DCMAKE_TOOLCHAIN_FILE=$PWD/out/work/xsdk/cmake/xsdk.cmake
  -DXSDK_TOOLCHAIN=$HOME/xsdk-gcc -DOPENRAC_PORT_WINDOW=OFF
  -DOPENRAC_ENHANCED_RENDERING=OFF -DOPENRAC_32BIT=ON
  "-DCMAKE_C_FLAGS=-I$PWD/tools/port-build/shim -include limits.h"
  "-DCMAKE_CXX_FLAGS=-I$PWD/tools/port-build/shim -include climits"`;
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
| M11–M20 | Não iniciados |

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

## Escopo

- **Agora:** Ratchet & Clank 1 (PS2).
- **Depois:** R&C2 e R&C3 com o mesmo pipeline.

## Próximos passos

1. M7: contrato de plataforma (vídeo, áudio, input, filesystem, memória) e
   runtime 360 sobre o xsdk.
2. M5: extração crua do TOC quando o port precisar dos assets (P08).
3. P05: spike de renderização para escolher o caminho B ou C (ADR-007).
