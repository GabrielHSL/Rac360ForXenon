# Status do desenvolvimento

Atualizado em: **2026-12-15**

## Handoff (retomar daqui)

- **Última sessão:** 2026-12-15 · Sessão 20 (primeira execução no console).
- **Estado:** M3, M4 e M6 concluídos; M5 com o TOC mapeado (P08); M7 em andamento:
  `platform/` com o contrato `rac::platform` (tempo, threads, memória, arquivos,
  log, vídeo, input, áudio) implementado para PC (testes passando) e 360 (título
  `platform_title.xex`). Falta o M7.5: documentar o runtime e testar no console.
- **Próximo passo:** M7.5: documentar o runtime do xsdk e testar
  `platform_title.xex` no console/Xenia (P11). Plano em
  `docs/40-status/PLANO-M7-2026-12-15.md`.
- **Bloqueio:** nenhum. A ISO USA foi removida; disco com ~12 GB livres. P11: o título
  rodou no console mas travou no primeiro frame (corrigido, falta retestar).
- **Ambiente:** Linux Mint 22.2 "Zara" (Ubuntu 24.04), máquina `remux-server`.
  MCPs `memory`, `filesystem` e `sequential-thinking` configurados. Toolchain
  xsdk em `~/xsdk-gcc` (GCC 15.3.0, powerpc-xsdk-elf); clone do xsdk em
  `/tmp/opencode/refs/xsdk` e árvore de build em `out/work/xsdk`.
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
| M7 · Contrato de plataforma e runtime 360 | Em andamento (M7.1–M7.4: base, vídeo, input, áudio; falta o teste no console) |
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

1. M7: contrato de plataforma (vídeo, áudio, input, filesystem, memória) e
   runtime 360 sobre o xsdk.
2. M5: extração crua do TOC quando o port precisar dos assets (P08).
3. P05: spike de renderização para escolher o caminho B ou C (ADR-007).
