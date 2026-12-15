# Backend 360 do port

O port do OpenRAC entrou no repositório em `port/` (commit `0b33c8e`, GPL-3.0,
S10). Este documento mapeia a camada de plataforma dele para o Xbox 360 e para o
contrato `rac::platform` do projeto (M7). É uma proposta de trabalho; a decisão de
arquitetura que ela levanta está em P17.

## Camadas

```
port/ (do jogo)        camada OpenRAC: window, pump, audio, clock, pad, input...
platform/ (nosso)     contrato rac::platform + backend 360 sobre o xsdk
runtime xsdk          kernel/XAM do 360 (game:, hdd:, XamInputGetState, áudio, present)
```

O ADR-004 diz que nosso trabalho é um backend 360 na camada de plataforma/port.
O ADR-007 adia o renderer (spike no M10).

## Mapeamento

| Componente da `port/platform` | No 360 | Onde |
|---|---|---|
| `window.h`/`window.cpp` (SDL3, contexto GL/Vulkan) | `rac::platform::Display` + `xsdk_present`; sem janela nem troca de modo | M7.2 |
| `pump.h`/`pump.cpp` (loop do evento) | loop do jogo: `begin`/`present` + `FramePacer` | M7.1/M7.2 |
| `clock.h`/`clock.cpp` (`FramePacer`) | `rac::platform::FramePacer` | M7.1 |
| `audio.h`/`audio.cpp` (SDL3 audio, 48 kHz estéreo s16) | `rac::platform::AudioOutput` (xsdk audio, 6 canais float) | M7.3 |
| `pad.h`/`input.h` (DualShock 2 a partir do teclado/gamepads) | `rac::platform::read_pad` (XamInputGetState) + mapeamento DS2 (a definir) | M7.4 |
| `players`, `bindings`, `controls_file`, `keyboard` | mapeamento de controles: teclado não existe no console; manter o pad 0 | M7.4 |
| `gpu_driver`, `display_hdr`, `performance_hint`, `show_folder`, `raw_mouse`, `touch_*`, `gyro`, `menu_chord`, `rumble` | específicos de desktop/mobile; `rumble` tem equivalente (`XamInputSetState`) | depois |
| `macos_app.mm`, `ios.h`, `android/` | não se aplica | — |
| `renderer/gl/` (OpenGL 4.1) e `renderer/vulkan/` | Xenos via `xsdk/gpu` — caminho B ou C do ADR-007 | M10 |

## Pergunta aberta (P17)

O port chama a interface `openrac::platform` diretamente. Duas formas de encaixar
o 360:

1. **Implementar a própria interface `openrac::platform` para o 360**, trocando
   os arquivos da camada por um backend (o nosso `rac::platform` vira a base de
   baixo nível).
2. **Manter `rac::platform` como contrato do produto** e adaptar o jogo a ele.

É uma decisão coberta pelo ADR-004 (e pelo ADR-007 para o renderer): precisa de ADR
antes de escrever código do port.

## Renderer: a ausência de OpenGL e o vulkan4xenon

O 360 não tem OpenGL. O port desenha com OpenGL 4.1 (ou OpenGL ES), com um
caminho Vulkan opcional em que o renderer GL roda sobre o `vkgl` (GL traduzido
para Vulkan). Do lado do 360, o ecossistema do xsdk tem:

- **vulkan4xenon** (S26): um subconjunto de **Vulkan 1.0** sobre a camada GPU do
  xsdk (ou seja, sobre o Xenos). O **dusklight-xenon** (S29) desenha por ele - é o
  precedente de um port de jogo rodando no 360.
- **SDL-xenon** (S27): SDL 3 portado para o xsdk, que é justamente a dependência
  da camada `openrac::platform`.
- **FAudio-xenon** (S28): a API do XAudio2 pelo FAudio, para o áudio.
- **aurora-xenon** (S30): a dashboard Aurora com backend vulkan4xenon.

Isso abre um caminho alternativo ao backend Xenos escrito do zero:

```
renderer GL do port -> vkgl -> Vulkan -> vulkan4xenon -> camada GPU do xsdk -> Xenos
```

A avaliar no spike do M10 (P18, ADR-007), sem decisão agora:

- cobertura do subconjunto Vulkan 1.0 pelo vulkan4xenon e o que o `vkgl` exige;
- desempenho da pilha (quatro camadas de tradução);
- superfície Vulkan via SDL-xenon versus o `xsdk_present` direto.

## Memória: experimento de viabilidade (2026-12-15)

O port reserva **4 GB de espaço de endereço** para mapear qualquer endereço do
guest como `base + endereço`, sem checagem (`port/runtime/memory.cpp`,
`kReservation = 0x100000000`). O Xenon é **32-bit** com 512 MB. O que o
experimento mostrou:

1. `gaddr` já é `uint32_t` (`runtime/include/openrac/guest.h`) - o modelo de
   endereços do jogo já é de 32 bits.
2. A tradução plano-para-host está centralizada em `G(a)`/`GADDR(p)` (macros de
   `guest.h`) e em `runtime/memory.cpp` - não espalhada pelo jogo. Um mapeamento
   por janelas com checagem é conceitualmente possível nesse ponto único.
3. A RAM principal é de 32 MB (`GUEST_RAM_SIZE`), igual à do EE - cabe folgado
   nos 512 MB do console.
4. O runtime depende de APIs do host que o 360 não tem: `sys/mman.h`/`memfd` ou
   `VirtualAlloc2`, `execinfo.h` e sinais (`runtime/memory.cpp`,
   `runtime/guest.cpp` não compilam para `powerpc-xsdk-elf`).
5. `__int128` (`openrac_u128`) não existe no PPC de 32 bits: os typedefs de
   `guest.h` precisam de um fallback.

Conclusão: **viável em princípio, não provado**. É um fork do runtime (não da
camada de plataforma), com custo de desempenho desconhecido no `G()` checado.

Sonda feita (`tools/ppc-probe/probe.sh`): com shims de compilação das chamadas de
host (`mmap`, `memfd_create`, `shm_open`, `backtrace`...) e um fallback de
`__int128`, `runtime/memory.cpp` e `runtime/guest.cpp` compilam para
`powerpc-xsdk-elf` com **0 erros**. Isso prova compilação, não comportamento: os
shims não implementam nada e o caminho de 32 bits da reserva ainda não existe.

Protótipo feito: `rac::guest::GuestWindow` (`platform/include/rac/platform/guest_window.h`)
mapeia regiões do guest em memória do host dentro de um espaço de 32 bits, com
aliases compartilhando memória (as visões cached/uncached da RAM), recusa de
endereço não mapeado, e rejeição de janelas sobrepostas ou que dão a volta no
espaço de endereços. Testado no PC e no título do console. Falta medir o custo
de um `G()` checado e integrá-lo ao `guest.h` do port.

## Referência externa analisada

`/home/gabriel/Documentos/ps2_to_xbox360_memory_runtime.md` (fora do repositório,
documento do usuário) compara memória e runtime PS2 × 360. O que é relevante:

- **Tradução de endereço por máscara** (seção 5A): `ps2Addr & 0x01FFFFFF` para os
  espelhos de RAM e uma checagem do scratchpad antes. É a mesma ideia do nosso
  `GuestWindow`, com uma ressalva: a máscara só vale depois de separar as regiões
  que não são RAM (`0x10000000` registradores da EE, `0x12000000` GS,
  `0x70000000` scratchpad, `0xE0000000` região do port) - mascarar tudo
  mapearia registradores em cima da RAM. O nosso protótipo faz a checagem
  explícita e recusa endereço não mapeado.
- **Seção 4** (tabela de tradução PS2 → 360): confirma que scratchpad, VU mem e
  espelhos são regiões pequenas, mapeáveis em arrays/buffers estáticos, e que a
  GPU lê da memória principal no 360 (no PS2 é DMA via GIF).
- **Seção 6** (GS → D3D9): estratégia útil para o renderer do M10 - interceptar
  as tags GIF, cache de texturas por `(TBP, formato, largura, altura)` e converter
  PSMT8/PSMT4 com paleta na CPU (o Xenos também não tem textura paletizada).
- **Seção 7** (coerência de cache): `__dcbst` antes de desenhar buffers escritos
  pela CPU e nunca ler de memória write-combined - é a mesma regra que o xsdk dá.

O que não se aplica: o documento assume XDK/Direct3D9/`XPhysicalAlloc`/
`VirtualAlloc` (SDK proprietário), enquanto usamos o xsdk; e ele não trata do
espaço de endereço de 32 bits, que é o nosso problema central.

## Build local do port (PC, referência)

O port precisa da árvore inteira do OpenRAC, não só de `port/`. O que entrou no
repositório e o que fica local:

- `port/`, `games/`, `sdk/` e `tools/` (do clone pinado) — o layout do upstream.
- `STANDALONE` na raiz: marca para `tools/openrac_common/paths.py` que este é um
  checkout autônomo do tooling (ele procura `games/` + `CONTRIBUTING.md` ou
  `STANDALONE`).
- `games/rac1/decomp` e `games/rac1/ntsc-decomp`: **só local**, symlinks para o
  clone pinado da decomp (`references/rac1-decomp`), ignorados pelo git.
- `tools/port-build/patches/0001-skip-parity-with-one-decomp.patch`: a paridade
  (`tools/versionmap/parity.py`) exige as quatro versões do decomp (PAL, PAL1,
  JP, NTSC) e não passa com uma; o patch pula o check no build local de
  referência (é aplicado e revertido em `port/`).

```sh
cmake -S port -B /tmp/opencode/port-build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/opencode/port-build --target openrac-rac1-pal -j4
```

## Próximos passos

1. Decidir o encaixe (P17) num ADR.
2. Trazer o build do port para o CMake do projeto com um preset 360 (toolchain do
   xsdk) e um preset PC de referência.
3. Substituir `window`/`pump`/`clock`/`audio`/`pad` pelo backend 360, um por vez,
   com o título de plataforma validando no console.
