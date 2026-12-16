# ADR-007 · Renderização GS → Xenos: spike antes da decisão

- **Status:** Aceito · decisão do caminho: **C** (2026-12-16, ver o fim)
- **Aprovado em:** 2026-12-15
- **Data:** 2026-12-15
- **Relacionado:** R02, ADR-004, ADR-005

## Contexto

O GS é um rasterizador fixo com 4 MB de VRAM própria; a Xenos é programável
(shaders SM3) com 10 MB de eDRAM e resolve explícito. Há três caminhos possíveis:

- **A. Emular o GS** (como PCSX2/ps2-native-recomp): fiel, mas pesado no PPE.
- **B. Reimplementar em alto nível** (como o OpenRAC no PC): reusa o renderer
  moderno do jogo, mas precisa ser portado para Xenos.
- **C. Gravar lotes do GS e redesenhar** (como o bt3xbx): preserva a semântica do
  jogo e é o caminho comprovado no 360, mas exige traduzir estados do GS para
  draws da Xenos.

## Decisão proposta

Não fechar agora: rodar um **spike comparativo** (M10) com um critério objetivo.

1. Primeiro alvo: reutilizar a semântica do renderer do OpenRAC (path B) sobre a
   camada de GPU do xsdk, começando por um nível pequeno e um efeito simples.
2. Em paralelo, protótipo de gravação/replay de comandos GS (path C) para um lote
   de triângulos texturizados.
3. Critérios de escolha: (a) desenhar um nível do R&C1 corretamente;
   (b) ≥ 30 fps estáveis no alvo mínimo; (c) esforço estimado de cada caminho.

Padrão recomendado se o spike empatar: **C como base** (comprovado no console),
com partes do renderer de alto nível (B) migradas onde ganharem desempenho.

## Consequências

- A decisão fica adiada por um marco curto, em vez de apostada.
- O contrato de vídeo deve ser abstraído para permitir A/B/C atrás da mesma API.
- A VU1 continua na CPU (ou vira vertex shader) independentemente do caminho.

## Alternativas consideradas

- Emular GS completo em software: pesado demais no PPE.
- Só alto nível: risco de não caber na Xenos/GPU do xsdk.
- Só gravação/replay: pode limitar efeitos e exigir muitos shaders.

## Decisão do caminho (2026-12-16)

O usuário escolheu o **caminho C** (gravar lotes do GS e redesenhar), a seguir
integralmente. O plano de implementação e o inventário do que existe estão em
[../10-arquitetura/RENDERER-360.md](../10-arquitetura/RENDERER-360.md).
