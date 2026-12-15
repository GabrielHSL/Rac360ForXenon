# ADR-002 · Referências externas somente-leitura com índice SOURCES.md

- **Status:** Aceito
- **Data:** 2026-12-15

## Contexto

O projeto depende de muitos repositórios externos (SDKs, ports, decompilações,
documentação). As opções eram: submódulos Git, cópias integradas ao histórico do
projeto, ou cópias somente-leitura indexadas.

## Decisão

Manter `references/` com cópias somente-leitura das fontes (fora do versionamento)
e um `docs/20-referencias/SOURCES.md` indexando origem (URL), commit, data,
licença e abrangência de cada fonte.

## Consequências

- O repositório não fica acoplado ao histórico nem às licenças de terceiros.
- A reprodução depende de registrar commits exatos em `SOURCES.md`.
- Licenças de cada fonte permanecem respeitadas; nada é redistribuído.
- Cópias locais de pesquisa desta sessão ficaram em `/tmp/opencode/refs/`.

## Alternativas consideradas

- Submódulos: mais acoplamento e manutenção; descartado.
- Cópia das árvores no repositório: peso, licenças e histórico poluído; descartado.
