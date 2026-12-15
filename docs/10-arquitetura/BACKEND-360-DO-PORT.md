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

## Próximos passos

1. Decidir o encaixe (P17) num ADR.
2. Trazer o build do port para o CMake do projeto com um preset 360 (toolchain do
   xsdk) e um preset PC de referência.
3. Substituir `window`/`pump`/`clock`/`audio`/`pad` pelo backend 360, um por vez,
   com o título de plataforma validando no console.
