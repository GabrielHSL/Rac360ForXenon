# Status do desenvolvimento

Atualizado em: **2026-12-15**

## Handoff (retomar daqui)

- **Última sessão:** 2026-12-15 · Sessão 44 (build 360 do port em andamento).
- **Estado:** o port do OpenRAC está importado e **compila e linka no PC**
  (`openrac-rac1-pal`, 47 MB). Para o 360, o configure com o toolchain do xsdk
  funciona e o build PPC do programa do jogo começou (`hostgen` roda;
  `common/crash.cpp` compila com shims). Parou nas duas primeiras lacunas de host
  do newlib do 360: `rusage.ru_maxrss` (`common/process.cpp`) e
  `CLOCK_THREAD_CPUTIME_ID` (`common/slow_cpu.cpp`).
- **Próximo passo exato:** fechar essas duas lacunas (shim ou patch de fonte),
  rodar
  `cmake --build /tmp/opencode/port-build-360 --target openrac-rac1-pal -j4`
  e repetir até o link. Ver P20.
- **Bloqueio:** nenhum; é trabalho manual pendente.
- **Ambiente:** Linux Mint 22.2 (Ubuntu 24.04), `remux-server`, 4 núcleos.
  Toolchain xsdk em `~/xsdk-gcc` (GCC 15.3.0); árvore do xsdk em
  `out/work/xsdk`; clone do xsdk em `/tmp/opencode/refs/xsdk`; decomp em
  `/tmp/opencode/refs/rac1-decomp`, ligada por symlink em `games/rac1/decomp` e
  `games/rac1/ntsc-decomp` (ignorados pelo git).
- **Builds:** PC em `/tmp/opencode/port-build`; 360 em
  `/tmp/opencode/port-build-360` (efêmeros: reconfigurar com
  `cmake -S port -B <dir> -G Ninja -DCMAKE_BUILD_TYPE=Release`; no 360 acrescentar
  `-DCMAKE_TOOLCHAIN_FILE=$PWD/out/work/xsdk/cmake/xsdk.cmake
  -DXSDK_TOOLCHAIN=$HOME/xsdk-gcc -DOPENRAC_PORT_WINDOW=OFF
  -DOPENRAC_ENHANCED_RENDERING=OFF -DOPENRAC_32BIT=ON
  -DCMAKE_C_FLAGS=-I$PWD/tools/port-build/shim
  -DCMAKE_CXX_FLAGS=-I$PWD/tools/port-build/shim`).
- **Patches aplicados em `port/` agora (reverter quando não precisar):**
  `tools/port-build/patches/0001-skip-parity-with-one-decomp.patch` e
  `0002-allow-32bit-build.patch` (`patch -R -p1 < ...`).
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
| M8 · Endianness e conversores | Em andamento (M8.1: memória do guest; M8.2 depende do port) |
| M9 · Float do PS2 | Em andamento (camada `ps2float` com testes x86; uso no port pendente) |
| M10–M20 | Não iniciados |

## Decisões aprovadas

- **ADR-001:** alvo `.xex` em console RGH/JTAG.
- **ADR-002:** referências somente-leitura + `SOURCES.md`.
- **ADR-003:** trilha de preparação (substituído pelo ADR-004).
- **ADR-004:** OpenRAC como upstream do jogo + trilha híbrida.
- **ADR-005:** saída por xsdk + `elf2xex.py` (XEX2 não assinado).
- **ADR-006:** modelo big-endian explícito.
- **ADR-007:** spike de renderização antes de escolher B ou C.
- **ADR-008:** licença do produto GPL-3.0.

## Escopo

- **Agora:** Ratchet & Clank 1 (PS2).
- **Depois:** R&C2 e R&C3 com o mesmo pipeline.

## Próximos passos

1. M7: contrato de plataforma (vídeo, áudio, input, filesystem, memória) e
   runtime 360 sobre o xsdk.
2. M5: extração crua do TOC quando o port precisar dos assets (P08).
3. P05: spike de renderização para escolher o caminho B ou C (ADR-007).
