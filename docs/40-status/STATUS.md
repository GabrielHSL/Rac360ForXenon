# Status do desenvolvimento

Atualizado em: **2026-12-15**

## Resumo

**Fase 0 concluída.** Base de referências completa (S01–S25), arquitetura aprovada
(ADR-004 a ADR-008), escopo travado em **Ratchet & Clank 1** e host confirmado:
**Linux Mint 22.2 "Zara"** (Ubuntu 24.04 LTS) na máquina `remux-server`.

Próximo marco: **M3 (ingestão de ISO)**. A implementação exige sair do Plan mode.

## Marcos

| Marco | Status |
|---|---|
| M0 · Estrutura documental, referências e ambiente | Concluído |
| M1 · Fontes do jogo consolidadas | Concluído (5 repositórios + 3 decomps) |
| M2 · Arquitetura aprovada | Concluído (ADR-004 a ADR-008 aceitos em 2026-12-15) |
| M3 · Ingestão de ISO | Próximo |
| M4–M20 | Não iniciados |

## Decisões aprovadas

- **ADR-001:** alvo `.xex` em console RGH/JTAG.
- **ADR-002:** referências somente-leitura + `SOURCES.md`.
- **ADR-003:** trilha de preparação (proposta híbrida; detalhada no ADR-004).
- **ADR-004:** OpenRAC como upstream do jogo + trilha híbrida.
- **ADR-005:** saída por xsdk + `elf2xex.py` (XEX2 não assinado).
- **ADR-006:** modelo big-endian explícito.
- **ADR-007:** spike de renderização antes de escolher B ou C.
- **ADR-008:** licença do produto GPL-3.0.

## Escopo

- **Agora:** Ratchet & Clank 1 (PS2, PAL v2.00 primária e demais versões suportadas pela decomp).
- **Depois:** R&C2 e R&C3 com o mesmo pipeline.

## Próximos passos

1. Preparar o ambiente no Mint 22.2 (apt base + toolchain xsdk).
2. M3: ingestão de ISO e manifesto de identidade.
3. M4: matching ISO ↔ decomp ↔ assets.
