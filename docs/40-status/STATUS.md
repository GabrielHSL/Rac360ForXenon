# Status do desenvolvimento

Atualizado em: **2026-12-15**

## Handoff (retomar daqui)

- **Última sessão:** 2026-12-15 · Sessão 15 (P01: toolchain xsdk; em andamento).
- **Estado:** M3, M4 e M6 concluídos; M5 com o TOC mapeado (extração crua adiada,
  P08). A imagem linkada a partir da decomp bate byte a byte com o executável
  retail (`check_image.py`: 0 diferenças). Toolchain xsdk em reconstrução.
- **Próximo passo:** terminar a build do xsdk (`make -j4` em `out/work/xsdk`) e
  empacotar um XEX de teste. Plano em `docs/40-status/PLANO-RUN-2026-12-15.md`.
- **Bloqueio:** nenhum. A ISO USA foi removida; disco com ~9,5 GB livres.
- **Ambiente:** Linux Mint 22.2 "Zara" (Ubuntu 24.04), máquina `remux-server`.
  MCPs `memory`, `filesystem` e `sequential-thinking` configurados. Toolchain
  xsdk em `~/xsdk-gcc` (GCC 15.3.0; rebuild em andamento, P01).
- **Referências:** clones em `/tmp/opencode/refs` (efêmeros). Restaurar com
  `tools/fetch-references.sh`.
- **Como retomar:** ler este bloco, `docs/40-status/PENDENCIAS.md` e a última
  entrada do `DEVLOG.md`.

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
| M5 · Extração de assets e overlays | Em andamento (TOC mapeado; extração crua adiada em P08) |
| M6 · Build de validação da decomp | Concluído (imagem idêntica ao retail) |
| M7 · Contrato de plataforma e runtime 360 | Próximo |
| M8–M20 | Não iniciados |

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

1. Preparar o ambiente no Mint 22.2 (apt + toolchain xsdk).
2. M3: ingestão de ISO e manifesto de identidade.
3. M4: matching ISO ↔ decomp ↔ assets.
