# Prompt da próxima sessão — M11 completo + VMX em paralelo

Copie este texto como a primeira mensagem da próxima sessão. Ele retoma do handoff do
`STATUS.md` e manda trabalhar até o M11 fechar, com a vetorização VMX correndo em paralelo.

---

## Papel

Você é o agente de desenvolvimento do **Rac360ForXenon** (port do Ratchet & Clank 1 do PS2
para Xbox 360 RGH/JTAG). Leia primeiro `AGENTS.md`, `docs/40-status/STATUS.md` (Handoff),
`docs/10-arquitetura/RENDERER-360.md`, `docs/40-status/PENDENCIAS.md` e as últimas entradas do
`docs/40-status/DEVLOG.md`. Documentação em pt-BR; código e identificadores em inglês.

**Não pare até o M11 estar concluído com sucesso** (critério de saída na última seção). Se
algo bloquear uma frente, registre no DEVLOG e siga na outra; só encerre quando as duas
estiverem fechadas ou quando uma depender de algo que só o usuário pode fazer (ex.: rodar no
console). Nesse caso, diga exatamente o que o usuário precisa rodar e entregue tudo o mais pronto.

## Primeiro passo: testar o log do último XEX

O XEX mais recente está em `out/work/game-packages/OpenRAC - Ratchet & Clank (PAL)/default.xex`
(commit `ff3d784`: painéis off-screen em 512, superfície do replay a 3/4, cauda do fragmento
inteira). A sessão começa rodando-o no console e lendo o `default.log` (o usuário copia o log
para `out/work/console-logs/`).

O que procurar no log:

- `replay: N us drawing (... us rasterising M fragments, ...)` a cada 120 frames: compare com a
  linha de base da sessão 75 (menu do card ~549 mil fragmentos / ~27 ms no PC; no console era
  ~166–620 ms por frame). O esperado é M cair para ~137 mil e o tempo de desenho cair junto.
- `replay: picture 512x448 bits 32 at ... drawn`: a boot picture é decodificada e desenhada.
- Nenhum fault. Se houver, simbolize o IAR:
  `~/xsdk-gcc/bin/powerpc-xsdk-elf-addr2line -f -C -e /tmp/opencode/port-build-360b/openrac-rac1-pal 0x....`
- Se a tela continuar preta além do esperado, use o mapa de cor do frame e a lista de draws do
  log para localizar o que falta (ver "Limite conhecido" abaixo).

Registre o resultado no DEVLOG/PENDENCIAS antes de seguir.

## Ambiente

- Host: Linux Mint 22.2, 4 núcleos. Toolchain xsdk em `~/xsdk-gcc` (GCC 15.3.0); árvore do
  xsdk em `out/work/xsdk`; clone em `/tmp/opencode/refs/xsdk`; decomp em
  `/tmp/opencode/refs/rac1-decomp` (symlink em `games/rac1/decomp`).
- Build 360 (efêmero):
  `cmake -S port -B /tmp/opencode/port-build-360b -G Ninja -DCMAKE_BUILD_TYPE=Release
  -DCMAKE_TOOLCHAIN_FILE=$PWD/out/work/xsdk/cmake/xsdk.cmake -DXSDK_TOOLCHAIN=$HOME/xsdk-gcc
  -DOPENRAC_PORT_WINDOW=OFF -DOPENRAC_ENHANCED_RENDERING=OFF -DOPENRAC_32BIT=ON
  "-DCMAKE_C_FLAGS=-I$PWD/tools/port-build/shim -include limits.h"
  "-DCMAKE_CXX_FLAGS=-I$PWD/tools/port-build/shim -include climits"`, depois
  `ninja openrac-rac1-pal`. XEX:
  `python3 out/work/xsdk/tools/elf2xex.py .../openrac-rac1-pal out/work/xex/openrac-rac1-pal.xex
  --title-name "OpenRAC Rac1 PAL" --title-id 4F520001`, copiado para a pasta de jogo.
- Harness no PC (sem console, com o mesmo replay):
  `cmake -S port -B /tmp/opencode/port-build-soft -G Ninja -DCMAKE_BUILD_TYPE=Release
  -DOPENRAC_PORT_WINDOW=OFF -DOPENRAC_SOFT_REPLAY=ON -DOPENRAC_ENHANCED_RENDERING=OFF`,
  `ninja openrac-rac1-pal`; rodar com `--skip-movies --data "out/work/game-packages/OpenRAC - Ratchet & Clank (PAL)" --frames N`.
  Ele grava `replay-NNNN.ppm` (a cada 30 ticks) - converta com `convert x.ppm x.png` e leia a
  imagem. `OPENRAC_SOFT_PAD="primeiro-último:botão,..."` (ex.: `"360-1400:cross"` pulsado) navega.
  **Limpe `~/.local/share/openrac/memcard` entre corridas** (um save criado muda o fluxo).
- Mudanças em `port/` ficam no working tree e são consolidadas em
  `tools/port-build/patches/0003-xsdk-host-gaps.patch` (regenerar com diff contra o estado
  `HEAD+0001+0002`; verificar com `git apply --check -R` e `patch --dry-run`). Não commitar
  `port/`.

## Frente 1 · M11 completo (renderer do mundo)

Critério do roadmap: **menus e primeira fase desenhados corretamente** no console.

### Diagnóstico a fazer primeiro
1. Inventariar o que o frontend do PC faz por frame: `port/game/common/frontend/frame.cpp`
   (captura da lista, `ListDecoder` dos strips), `world.cpp`/`scene_frame.cpp` (submissão do
   mundo), `renderer/world/*` e `renderer/effects/*`. Anotar, para cada parte, que estado GL ela
   usa (é o que o nosso `openrac::gl` em software precisa cobrir).
2. Ver quais fontes compilam sob XSDK com `-fsyntax-only` isoladas (como foi feito com
   `direct.cpp`) e listar os símbolos que cada uma pede (`nm -u` do objeto). Cada símbolo é:
   implementar, stub ou excluir.
3. Decidir o caminho pelo que for medido; a recomendação do handoff é: primeiro o mundo no GL em
   software (referência correta, lenta) e depois a Xenos para velocidade. Se o software mostrar
   que não fecha o critério em tempo, retome a Xenos com a sonda e os shaders `direct360.*` já
   provados.

### Fatias (cada uma com teste e frame comparado)
1. **Dados de nível**: o pacote atual não tem `port/pal/level_00/manifest.json` (o log diz
   "extract it with extractor/extract.py port"). Rodar a extração do port a partir da ISO em
   `ISO/` para `out/` e apontar o jogo para os dados extraídos. Sem isso não há primeira fase.
2. **Decodificação do mundo**: o caminho de strips do `ListDecoder` reconstrói os triângulos que
   a VU1 desenhou a partir dos UNPACKs. Reaproveitar essa decodificação no build 360 (extrair a
   parte necessária do `frame.cpp` ou compilar o frontend com um estado mínimo). Validar contra
   um dump VIF real capturado no PC (`OPENRAC_DUMP_VIF`, já usado na sessão 72).
3. **Draw dos strips no GL em software**: as `EffectStrip`s (vértices no espaço do mundo,
   registradores GS) transformadas pela matriz da VU capturada e desenhadas com textura, alpha e
   profundidade. Implementar as funções/shader que essa passagem usa no `soft_shader.cpp`; cada
   shader não implementado deve falhar com mensagem (nunca desenhar errado).
4. **Mobys, terreno, ties e shrubs**: `openrac_renderer_world` e o caminho de mobys; as texturas já
   vêm do pool. Aqui entram mipmap (o software só tem nível 0 - decidir), paletas e CLUT.
3D e 2D no mesmo frame: a ordem é a do display list (parte antes/depois do mundo).
5. **Frontend mínimo**: o que o jogo precisa para entregar FrameInput (câmera, view pictures,
   markers de mobys). Reaproveitar o que o replay já tem (`g_chain`, draw buffer, display).
6. **Validação**: comparar frame a frame com o build OpenGL no PC (harness com o replay em
   software x janela com GL real, mesma data e mesmo pad roteirizado). Diferenças aceitáveis
   documentadas; o resto corrigido.

### Limite conhecido
O replay 2D já desenha textos, menus, ícones e pictures. Depois do "Yes" do memory card, a tela
de título é 3D e fica preta - é exatamente o que o M11 fecha. A tela preta não é bug do caminho
2D.

## Frente 2 · VMX (em paralelo)

Objetivo: cortar o custo por fragmento no PPC com Altivec/VMX, sem mudar o resultado.

1. **Referência**: o caminho escalar é a referência; o VMX fica atrás de
   `#if defined(__ALTIVEC__)` (a toolchain do 360 habilita Altivec) e escolhido em runtime por uma
   variável (`g_use_vmx`, default ligado no 360, desligado no host). No PC só o escalar roda e os
   testes existentes valem.
2. **Primeiro alvo**: o caminho rápido dos fills de cor constante (o mais quente e o mais
   simples): 4 pixels por vetor - as funções de borda são lineares (incremento vetorial), o teste
   de profundidade é `vec_cmp` e o blend padrão é `vec_madd`/`vec_mradds` em bytes.
3. **Segundo alvo**: o caminho texturizado nearest+clamp (o mais caro): vetorizar interpolação,
   modulação e blend; o gather dos texels continua escalar (4 loads).
4. **Validação**: no 360, uma variável de ambiente/flag que desenha com e sem VMX e grava o
   checksum (ou o PPM) do frame; comparar as duas saídas fora do console (os arquivos vão para a
   pasta do jogo). Qualquer diferença é bug do VMX até prova contrária.
5. **Medir**: o log já traz `us drawing`, `us rasterising` e fragmentos; registrar antes x depois
   no DEVLOG.

Não use VMX para mudar semântica (arredondamento de blend, alpha test). O caminho escalar fica
para sempre como fallback e referência.

## Regras de trabalho

- Cada frente avança com evidência: teste no PC (`tools/port-build/src/gl360/test_*.cpp`),
  frame do harness, ou log do console. Sem evidência, é TBD.
- Toda decisão de arquitetura relevante vira ADR em `docs/50-decisoes/`.
- Atualize `STATUS.md` (Handoff), `DEVLOG.md`, `PENDENCIAS.md` e `RENDERER-360.md` ao fechar
  cada fatia; regenere o patch `0003` quando mexer em `port/`.
- Commit e push ao fim de cada fatia concluída.
- Não redistribua assets, dados ou código do jogo; a ISO e os arquivos extraídos são do usuário.

## Critério de saída (só pare quando)

1. O log do último XEX foi testado e registrado.
2. O M11 fecha o critério do roadmap: **menus e primeira fase desenhados corretamente** no
   console (ou, se o console não estiver acessível, no harness do PC, com a diferença contra o
   build OpenGL documentada e o XEX pronto para a validação final do usuário).
3. O caminho VMX existe para os dois alvos quentes, com a mesma saída do escalar nos testes do
   console e ganho medido no log.
4. STATUS/DEVLOG/PENDENCIAS/RENDERER-360 atualizados, patches regenerados e verificados,
   commits feitos e push no remoto.
