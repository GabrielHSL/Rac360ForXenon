# ADR-009 · Backend 360 como implementação da interface do port

- **Status:** Aceito
- **Aprovado em:** 2026-12-15
- **Data:** 2026-12-15
- **Relacionado:** ADR-004 (base do port), ADR-005 (toolchain), ADR-006 (endianness), ADR-007 (renderização)

## Contexto

O port do OpenRAC foi vendorizado em `port/` (commit `0b33c8e`, GPL-3.0). Ele é um
port para PC de 64 bits: o jogo decompilado compila para o host, as chamadas às
bibliotecas da Sony/989 são substituídas pela camada `openrac::platform`
(SDL3/OpenGL/Vulkan) e a memória do guest é uma reserva plana de 4 GB
(`port/runtime/memory.cpp`).

No Xbox 360 não há SDL3, OpenGL nem espaço de endereço de 64 bits. O ADR-004 já
diz que o nosso trabalho é um backend 360 na camada de plataforma/port. Faltava
decidir *onde* esse backend se encaixa: dentro da interface do upstream ou
trocando o contrato do jogo.

## Decisão

O backend 360 **implementa a interface `openrac::platform`** do upstream, em vez
de alterar os pontos de chamada do jogo para um contrato próprio
(`rac::platform`).

- `rac::platform` (M7) passa a ser a camada de baixo nível do 360: display,
  áudio, input, tempo, memória sobre o xsdk.
- O que o port chama de `openrac::platform` (window, pump, clock, audio, pad,
  input) é provido por um backend 360 por cima dessa camada.
- O renderer é tratado à parte: o ADR-007 decide o caminho (B ou C) no spike do
  M10; o 360 não tem OpenGL, então o backend de desenho é nosso de qualquer modo.

## Consequências

- O diff que mantemos fica confinado a arquivos novos (backend) + o backend do
  renderer; o código do jogo e da plataforma do upstream não é alterado.
- Rebase: dá para atualizar `port/` a partir do clone pinado e reaplicar o
  backend, herdando correções do upstream.
- O problema de memória **não** é resolvido por esta decisão: o modelo de 4 GB é
  do `runtime/`, e o Xenon é 32-bit com 512 MB. É um fork do runtime, a ser
  prototipado cedo (o M8 já começou a camada de memória do guest).
- O renderer continua sendo trabalho nosso (ou avaliado com o vulkan4xenon, que
  é um subconjunto de Vulkan 1.0 sobre a camada GPU do xsdk; TBD no M10).
- Licença: o port é GPL-3.0 e o produto segue GPL-3.0 (ADR-008).

## Alternativas consideradas

- **Opção 2: `rac::platform` como contrato do produto, adaptando o jogo.** Daria
  mais controle, mas alteraria código upstream em vários arquivos, tornando
  todo rebase um conflito, e não resolveria memória nem renderer (eles vivem
  fora da camada de plataforma). Rejeitada.
- **Não importar o port e seguir só com a decomp.** Mais isolado, mas joga fora
  o engine de port do OpenRAC, que é o upstream escolhido no ADR-004.
