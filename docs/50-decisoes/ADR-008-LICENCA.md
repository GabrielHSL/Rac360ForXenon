# ADR-008 · Licença e distribuição do projeto

- **Status:** Aceito
- **Aprovado em:** 2026-12-15
- **Data:** 2026-12-15
- **Relacionado:** ADR-004

## Contexto

As fontes têm licenças diferentes: decomp GPL-3.0 (S23–S25), OpenRAC por
diretório (S10), xsdk MIT (S08), libxenon BSD-3 (S01), SDL LGPL-2.1 (S02/S03),
PS2Recomp GPL-3.0 (S11), ps2-native-recomp MIT (S13), bt3xbx AGPL-3.0 (S14),
psretrox CC BY-NC-SA 4.0 (S12).

## Decisão proposta

- **Licença do produto: GPL-3.0**, porque o port compila código das decomps
  (GPL-3.0) e pode derivar do PS2Recomp.
- Componentes MIT/BSD/LGPL mantêm seus avisos; nenhum código de terceiro é
  relicenciado.
- **Não incorporar** código AGPL-3.0 (bt3xbx) nem CC BY-NC-SA (psretrox) no
  produto: eles são referência de estudo.
- Distribuição: código e ferramentas apenas; **nenhum asset, ISO ou executável de
  jogo**. O usuário fornece a ISO.
- `references/` fora do versionamento, com origem, commit e licença em
  `SOURCES.md`.

## Consequências

- O produto é copyleft; qualquer release binário precisa acompanhar as fontes.
- A escolha evita contaminação por AGPL/NC.
- O SDK xsdk (MIT) pode ser usado na saída com seus avisos preservados.

## Alternativas consideradas

- MIT/Apache no produto: incompatível com linkar a decomp GPL-3.0.
- AGPL: herdaria obrigações mais fortes sem necessidade.
