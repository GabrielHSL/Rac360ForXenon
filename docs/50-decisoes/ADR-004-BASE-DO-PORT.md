# ADR-004 · Base do port: OpenRAC como upstream do jogo, trilha híbrida

- **Status:** Aceito
- **Aprovado em:** 2026-12-15
- **Data:** 2026-12-15
- **Relacionado:** ADR-003 (trilha de preparação)

## Contexto

Temos três decomps matching completas (S23–S25), o port do OpenRAC para PC (S10)
e duas implementações de recompilação binária do PS2 (S11, S13). A pergunta é de
onde parte o nosso port para o Xbox 360.

## Decisão proposta

Trilha híbrida com prioridade no código-fonte:

1. **Upstream do jogo:** OpenRAC (decomp matching + engine de port).
2. **Nosso trabalho:** um backend Xbox 360 na camada de plataforma/port
   (`platform/`, renderer, áudio, input, filesystem), mantendo o jogo em C.
3. **AOT binária:** só onde a decomp não cobre (IRX, microcódigo VU específico,
   versões sem decomp) e como ferramenta de validação diferencial.

## Consequências

- Menor risco de completude (R07), pois a lógica vem de C casado byte a byte.
- Dependência do OpenRAC: precisamos acompanhar suas versões e patches.
- Obrigação de matching ISO ↔ versão da decomp (serial, região, hash).
- A ISO continua sendo a entrada do produto: identidade da versão e assets.
- Se derivarmos do OpenRAC/decomp (GPL-3.0), o produto herda obrigações de
  copyleft (ver ADR-008).

## Alternativas consideradas

- **AOT binária pura** (PS2Recomp/ps2-native-recomp): genérica, mas traduz MIPS
  para C++ e precisa de runtime completo + backend 360; muito mais custo.
- **Port puro**: rápido, mas ignora a ISO como entrada além de assets e não gera
  o pipeline "ISO → XEX" pedido.
