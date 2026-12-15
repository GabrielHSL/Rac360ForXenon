# Pendências

Registro de itens abertos com ID estável. Fechar um item = mudar o status e
registrar a evidência (commit, teste, log). Não apagar linhas: itens fechados
ficam com `fechada`.

Formato: `ID | aberta em | área | descrição | status | evidência`

| ID | Aberta em | Área | Descrição | Status | Evidência |
|---|---|---|---|---|---|
| P01 | 2026-12-15 | ambiente | Instalar dependências apt e a toolchain xsdk no Mint 22.2 | aberta | - |
| P02 | 2026-12-15 | ingestão | Obter a ISO PAL v2.00 e descartar a USA em `ISO/` | fechada | ISO PAL em `ISO/`, sha256 `0f18a6…`; USA removida |
| P03 | 2026-12-15 | matching | Confirmar serial e versão da ISO pelo `SYSTEM.CNF` | fechada | `SCES_509.16`, VER 2.00, VMODE PAL, volume RATCHETANDCLANK |
| P04 | 2026-12-15 | decomp | ~91 funções não casadas no NTSC-U (só relevante se a USA voltar ao escopo) | aberta | `progress/us/report.json` do `rac1-decomp` |
| P05 | 2026-12-15 | renderização | Escolher caminho B (renderer de alto nível) ou C (replay do GS) no spike M10 | aberta | ADR-007 |
| P06 | 2026-12-15 | referências | Restaurar clones locais quando `/tmp` for limpo | aberta | `tools/fetch-references.sh` |
| P07 | 2026-12-15 | ingestão | Implementar o parser do TOC do R&C (LBA 1500) para listar/extrair níveis e assets | em andamento | `tools/rac_toc.py` lista grupos e níveis; extração pendente |
