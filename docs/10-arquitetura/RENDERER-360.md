# Renderer do 360 pelo caminho C (replay do GS)

- **Status:** em implementação (fatia 2 pela 2b: shader próprio mínimo; backend `openrac::gl` em software feito e integrado ao build 360)
- **Mudança de rumo (2026-12-16):** a rota de portar os shaders do port pelo `xsc`
  foi **posta de lado** (2a) e adotada a **2b**: manter o interpretador GS e o
  encaixe `openrac::gl`, escrevendo o nosso par de shaders Xenos mínimo, que
  cresce por recurso. O `direct.frag` do port foi restaurado ao original; as
  regras descobertas do `xsc` abaixo continuam valendo como referência.
- **2b começada (2026-12-16):** o nosso par de shaders de replay
  (`tools/port-build/src/shaders/direct360.vert/.frag`, interface do `direct.vert`
  do port) compila para microcódigo Xenos: 100 e 500 words.
- **Data:** 2026-12-16
- **Relacionado:** ADR-007 (decisão C), ADR-009, P23

## O que já existe

- O port interpreta os pacotes GIF/GS em `port/renderer/direct/` (7.107 linhas só em
  `direct.cpp`/`direct.h`/`gs.h`/`draw_state.h`): estado do GS, texturas, vértices e a
  montagem dos draw calls.
- Todo o desenho chama o GL por um único ponto: o namespace `openrac::gl`
  (`port/renderer/gl/gl.h`, 478 linhas), que declara só o que o renderer usa (~100
  entry points) com os nomes e constantes do GL. `direct.cpp` faz 139 chamadas
  `gl*`.
- O port tem backend OpenGL e Vulkan no PC; no 360 não há nenhum dos dois.
- O display do 360 já funciona (`rac::platform::Display`, validado no console).

## Onde o backend C do 360 se encaixa

O caminho C tem duas metades:

1. **Gravar os lotes do GS** (já existe: o interpretador direto produz draws com
   estado e vértices).
2. **Redesenhar na Xenos**: implementar o desenho por trás da interface que o
   renderer usa e traduzir o estado GS para a GPU do xsdk (`xsdk/gpu.h`,
   comandos por anel; ou `vulkan4xenon`, que é Vulkan 1.0 sobre ela).

O encaixe preferido é `openrac::gl`: uma implementação do namespace para o
360, sem tocar no interpretador. Isso mantém o mesmo código de jogo no PC e no
console e é o que permite comparar saída.

## Dificuldades medidas

- **Shaders**: o renderer compila GLSL em tempo de execução
  (`renderer_shaders.h`); a Xenos precisa de microcódigo de vertex/pixel shader
  equivalente. É a parte mais cara: cada shader do port vira um par de shaders
  Xenos.
- **Texturas**: formatos PS2 (paletizados, swizzled) → formatos Xenos; o port já
  converte para GL, então a conversão em si existe, falta o upload na Xenos.
- **Framebuffer/feedback**: o renderer lê o framebuffer de volta
  (`glCopyTexSubImage2D`, `glReadPixels`); a Xenos com resolve explícito exige o
  caminho inverso.
- **Desempenho**: o PPE também roda o jogo; o desenho precisa sair da CPU.

## Resultado da fatia 1 (2026-12-16)

- `openrac_xenos_probe` rodou no console: o triângulo com cantos vermelho/verde/azul
  foi desenhado sobre o fundo cinza **perfeitamente** (relato do usuário; log
  `xenos-probe-default.log` em `out/work/console-logs/`).
- Prova feita: carregar microcódigo de shader, aplicar layout de vértices, subir
  vértices para a GPU, desenhar, resolver e mostrar pelo display - tudo por
  código nosso sobre a xsdk.

## Plano por fatias

1. **Prova de desenho na Xenos dentro do port**: um triângulo de tela cheia com
   uma textura e um pixel shader mínimo, apresentado pelo `Display`. Valida o
   upload de textura, o vertex/pixel shader e o comando de draw pelo código do
   port. (A xsdk já tem exemplos e shaders.)
2. **Implementação de `openrac::gl` para o 360**: as funções de estado
   (glEnable/glDepthFunc/glBlendFunc...), depois texturas e buffers, por fim
   `glDrawArrays`. **Shaders pré-compilados**: os 25 fontes GLSL do port
   (`port/renderer/shaders/*.vert/.frag/.glsl/.comp`) são traduzidos para
   microcódigo Xenos em tempo de build e carregados no runtime
   (`xsdk_shader_load`); `glCreateShader`/`glCompileShader` viram uma tabela
   fonte → par Xenos, sem compilador no console. O xsdk tem o
   pipeline: `tools/build_shaders.py` leva cada `.vert`/`.frag` a SPIR-V pelo
   `glslang` e o compilador `xost` (`libxsc.so`) do xsdk o traduz para microcódigo
   Xenos (S08). Ou seja, a tradução GLSL → Xenos é do próprio xsdk; o nosso
   trabalho é rodar esse pipeline nos 25 shaders do port e ligar a tabela
   fonte → par Xenos no `openrac::gl`.
   - **Primeiro obstáculo medido (2026-12-16):** o GLSL do port é de OpenGL. O
     `glslang -V` do pipeline exige locations explícitas nos varyings
     (`--auto-map-locations` resolve) e uniforms em bloco (os `uniform` soltos
     do port não passam). Com `-G` (SPIR-V de OpenGL) o `direct.vert` compila;
     se o `xsc` aceita SPIR-V de OpenGL é TBD. Sem isso, cada shader teria de
     ser reescrito para o estilo Vulkan (UBOs).
   - `glslang` 16.3.0 foi compilado do fonte que o build do port já traz
     (`/tmp/opencode/glslang-build/StandAlone/glslang`); o `libxsc.so` do host
     existe em `out/work/xsdk/build/host/libxsc.so`.
   - **Medido (2026-12-16)**: dos 18 `.vert`/`.frag`, com os aliases `mp_*`
     injetados como o `shader_precision.h` faz (fp32), 14 passam no `glslang -G
     --auto-map-locations` e **5 chegam a microcódigo Xenos** pelo `xsc`. O
     `xsc` aceita SPIR-V de OpenGL (não é preciso reescrever para UBOs). As
     falhas restantes: `xsc: refused` (recurso não suportado), `xsc: malformed`
     e 3 erros do glslang (`tfrag.vert`, `tfrag.frag`, `tie.frag`) - cada shader
     é um caso a portar. O header Xenos gerado começa com o mesmo magic
     (`0x102A1101`) do shader da sonda.
   - **Os shaders não são arquivos completos**: o runtime os monta em C++
     concatenando trechos (ex.: `world/tfrag.vert` usa `kNoLights` de
     `world_lights.glsl`, sem `#include` nenhum no arquivo) e injeta os aliases
     `mp_*`. A montagem foi replicada offline (compose do
     `world/shader_sources.cpp` + injeção dos aliases): os 4 estágios de
     `tfrag`/`tie` passam no `glslang -G --auto-map-locations
     --auto-map-bindings` e o **`xsc` recusa os 4**. O próximo passo é bisseccionar
     o que o `xsc` recusa: o wrapper Python só dá o status (`refused`, igual com
     otimização ligada ou desligada) e a documentação do `xsc` lista as
     construções não suportadas (`xenos-toolchain/docs/xsc.md`) - a bissecção é
     por construção, comparando com a lista.
   - **Bisseção feita (2026-12-16)**: os trechos comuns (`world_common`,
     `world_lights`, `display_blend`) compilam sozinhos para a Xenos (OK nos
     dois estágios). A recusa vem do corpo dos estágios de `tfrag`/`tie`, que têm
     9–15 construções de controle de fluxo (`if`/`for`) no vertex e 2 no
     fragment - e o `xsc` recusa helper com controle de fluxo/`if`. Ou seja:
     esses shaders exigem reescrita para o subconjunto do `xsc`, ou um par
     Xenos mínimo escrito à mão para o replay do GS.
   - **Bisseção do `direct.frag` (2026-12-16)**: com uma `main` mínima tudo compila;
     das sondas mínimas: amostragem de textura simples e `if` sobre **varying**
     compilam; o que o `xsc` recusa é a leitura de um **uniform `int`**
     (`uniform int textured` lido como `float(textured)` ou em comparação),
     enquanto um uniform `float` compila. É o próximo ponto: entender como um
     int uniform deve ser declarado/lido (a doc do xsc fala de `b#`/`i#`).
     Testadas as alternativas: int em bloco std140, `bool`, `uint`, `ivec4`,
     int como contador de loop e int no vertex - **todas recusadas**
     (`uniform uint` chega a `malformed`). A adaptação escolhida é declarar os
     ints como `float` no pipeline do 360 (o backend `openrac::gl` guarda o
     valor como float); com isso o `direct.frag` passa no glslang mas o `xsc`
     ainda recusa, então há ao menos outra construção a isolar.
   - **Minimização automática do `direct.frag` (2026-12-16)**: reduzindo o shader
     linha a linha enquanto o `xsc` recusa, o caso mínimo caiu num helper
     `sample_scaled_picture` com `if` + retorno antecipado. Sondas: helper com
     `if`/return é **recusado**; helper simples e helper com `dFdx`/`dFdy` são
     aceitos. Regra de portação: nenhum controle de fluxo dentro de helpers
     (usar expressões/ternários ou mover o branch para a main).
3. **Primeiro shader do GS** traduzido (triângulo texturizado do mundo).
4. **Título desenha** (menus) e depois **um nível**, comparando com o build x86.
5. **Medir fps** e otimizar (VU1, batches, eDRAM).

## O encaixe do `openrac::gl` em software (inventário de 2026-12-17)

O núcleo do renderer compila isolado no host com:
`-I port -I port/runtime/include -I port/game/common/include -I sdk/include -I <generated>`
(`direct.cpp` → objeto, sem erro). O objeto pede:

- **48 funções de `openrac::gl`**: estado (`glEnable/glDisable/glDepthFunc/glDepthMask/
  glColorMask/glBlendFuncSeparate/glBlendEquation/glBlendColor/glViewport/glScissor/
  glClearColor/glClearDepth/glClear`), texturas e samplers (`glGenTextures/glBindTexture/
  glActiveTexture/glTexImage2D/glTexParameteri/glGenSamplers/glBindSampler/
  glSamplerParameteri/...`), buffers e VAOs (`glGenBuffers/glBindBuffer/glBufferData/
  glBufferSubData/glGenVertexArrays/glBindVertexArray/glEnableVertexAttribArray/
  glVertexAttribPointer/...`), framebuffers (`glGenFramebuffers/glFramebufferTexture2D/
  glFramebufferRenderbuffer/glRenderbufferStorage/glCopyTexSubImage2D/...`), uniforms
  (`glUniform1i/1f/2f/3f`) e `glDrawArrays`.
- Nenhuma função de shader: a compilação de shader é de outra unidade, que o backend 360
  substitui pela tabela fonte → programa em software.

Plano do backend de software: (1) as 48 funções sobre o rasterizador
(`soft_raster`), com framebuffers/renderbuffers como imagens na memória do host,
buffers como vetores, texturas decodificadas por `ps2_texture::decode`; (2) a camada
de shader com as equivalências em C++ para os shaders que o jogo usa; (3) o
`DirectRenderer` no build 360, no lugar do backend GL.

## Resultado do backend em software (2026-12-17)

- **`tools/port-build/src/gl360/soft_gl.{h,cpp}`** implementa a tabela de `gl.h` sobre o
  `soft_raster`: objetos (texturas 0xAARRGGBB, samplers, buffers, VAOs por location, FBOs,
  renderbuffers de cor/profundidade, shaders e programas), estado fixo e o draw que executa o
  `direct.vert`/`direct.frag` por vértice/pixel. `load()` devolve true sem loader.
- **`soft_shader.cpp`** substitui `renderer/gl/shader.cpp` no 360: a classe `Shader` sobre os
  programas do GL em software, reconhecidos pelo texto GLSL (o par direto e a variante mascarada).
- **`soft_raster`** ganhou o estado do replay (blend com fatores/equação do GL, função/máscara de
  profundidade, máscara de cor, alpha test do shader, fog, filtro/wrap, S/Q, distância de fonte,
  `source_scale`), com defaults que mantêm o primeiro passe.
- **Integração:** `port/CMakeLists.txt` define `openrac_renderer_360` no build xsdk (direct, pool
  de texturas e dependências, `soft_*`, texto dos shaders diretos); `Games.cmake` o liga ao jogo
  com `OPENRAC_XSDK_RENDER=1`; `program/game_host.cpp` entrega a lista VIF1 e `program/vsync.cpp`
  apresenta o frame.
- **`soft_present.cpp`** caminha a cadeia DMA em memória do jogo, filtra o stream VIF para os
  DIRECT (pulando UNPACK/MPG/MSCAL pelos tamanhos), submete ao `DirectRenderer` e escreve o frame
  de 512x448 no frente do display 720p no layout tiled da Xenos (`xsdk_tiled_2d`, via xenia).
- **Validação no PC (sem console):** `test_soft_gl` (programa direto, VAO, textura, FBO, cópia,
  blend) e `test_direct_soft` (o `DirectRenderer` e o `GifInterpreter` reais sobre o GL em
  software, sprite vermelho e texturizado, a boot picture) - **PASS**.

## No console (2026-12-17, sessão 72)

- O replay rodou no console e desenhou o texto legal, o "Press Start" e o menu sim/não com os
  ícones dos botões; o pad responde. Três defeitos foram achados pelos logs:
  1. o UNPACK do stream VIF era dimensionado pelo imediato (endereço na VU1), não pelo campo
     NUM (bits 16-23): o stream desalinhava e o interpretador recebia lixo. Descoberto com um
     dump VIF real capturado no PC (`OPENRAC_DUMP_VIF`) e rodado pelo mesmo caminho; o filtro é
     `soft_vif.cpp`, testável no PC;
  2. o `read32`/`read64` do `direct.cpp` não trocava os bytes no PPC big-endian;
  3. o draw buffer não seguia o display (0xE00/416 no display de 448 linhas), então o 2D ia
     para um alvo off-screen e a tela só recebia o clear.
- As **pictures** nativas (boot pictures, fundos de menu), que só o frontend da janela
  desenhava, passaram a ser decodificadas e desenhadas pelo replay a partir da memória do jogo
  (`openrac_frame_picture_image` → `openrac::replay::picture_image`).
- O frame é medido no log (desenho × escala, mapa de cor do frame, draws com cor e caixa). O
  frame ainda está lento no PPE; é o próximo trabalho.

## VMX no rasterizador (2026-12-17)

O caminho vetorial do rasterizador em software (`soft_vmx.h`, `soft_raster.cpp`)
é a mesma fonte compilada de duas formas: Altivec de verdade no 360
(`__ALTIVEC__`, com `-mcpu=cell`) e uma emulação elemento a elemento sobre os
tipos vetoriais do GCC no host. `g_use_vmx` escolhe em runtime - ligado no 360,
desligado no host, e `OPENRAC_VMX=0/1` força um dos dois no replay, que também
grava o checksum do frame no log (`replay: frame N checksum ... (vmx X)`) para
comparar as duas saídas.

Dois alvos quentes, ambos com a mesma saída do caminho escalar verificada por
`test_soft_raster` (pixels e profundidade, bit a bit, em várias combinações de
blend, máscara de cor, fog e funções de profundidade):

1. **Fill de cor constante** (o caminho rápido do replay): 4 pixels por vetor,
   bordas incrementais, teste de profundidade com comparação vetorial e blend
   padrão em bytes inteiros de 16 bits (`vmladduhm`; a soma de 17 bits estoura
   o lane, mas o byte lido são os bits 8..15, que o estouro não toca).
2. **Texturizado nearest+clamp**: interpolação dos atributos, modulação, clamp
   e blend vetorizados; o gather dos texels continua escalar (4 cargas), e
   perspectiva/divisão por Q ficam fora do kernel (caem no escalar).

O harness no PC confirmou checksums idênticos com `OPENRAC_VMX=0` e `=1` em
toda a corrida (1.100 ticks, até o título). O ganho é do console: a emulação do
host troca instruções por laços escalares e não mede o Altivec - fica para a
validação do usuário no 360, comparando os tempos do log com o mesmo checksum.

## M11 · O mundo no harness do PC (2026-12-17)

O M11 desenha o mundo que o jogo produz. A investigação desta sessão fixou o
caminho (ADR-012):

- **O replay 2D não pode desenhar o 3D**: a geometria do mundo sai da VU1 pelo
  XGKICK; o stream VIF1 capturado só carrega `UNPACK`/`MPG`/`MSCAL` para ela.
  Depois do "Yes" do memory card a tela fica preta porque o título é 3D.
- **O caminho do jogo é a cena (`port/scene`, Trilha B), não os world
  renderers soltos (`port/renderer/world`, Trilha A)**: `use_level`
  (`frontend/world.cpp`) monta `LayerRenderer` por camada sobre o `LevelScene`;
  a Trilha A só tem o teste `gl_smoke` como cliente.
- **Inventário do `openrac::gl` no caminho do mundo**: 43 símbolos pedidos,
  37 já implementados no soft GL, 5 stubs (`glBindBufferBase`,
  `glGetUniformBlockIndex`, `glUniformBlockBinding`, `glTexBuffer`,
  `glFinish`) e nenhum faltando. O que falta são os **programas de shader** da
  cena, não as entry points.
- **Todas as fontes do frontend e do mundo compilam no XSDK** com
  `-fsyntax-only` e `-DOPENRAC_FRONTEND=1` (frame.cpp, world.cpp,
  scene_frame.cpp, renderer/world/*, renderer/effects/*, com os headers
  gerados de shader).

### Dados de nível

O pacote do console não tinha `port/pal/level_NN`. O export foi gerado com o
extrator do próprio OpenRAC a partir da ISO do usuário
(`extract.py port ... --anywhere`, clone em `/tmp/opencode/refs/OpenRAC`):
21 níveis (00..18, 98 de voo, 99 de título), **807 MB** em
`out/work/game-packages/OpenRAC - Ratchet & Clank (PAL)/port/pal`, com
`manifest.json`, `placements.json`, glTF, texturas, PVS e `levels-4.json`.

### Referência OpenGL

O build de janela do port foi rodado sob Xvfb com llvmpipe
(`--window --data <pacote>`, `SDL_AUDIODRIVER=dummy`, `OPENRAC_SOFTWARE_GL=1`)
e desenha o nível 99 (título) nativamente - 104 modelos, a cena com planetas,
estrelas, logotipo, construções e o Ratchet. É o frame de referência do M11;
o replay em software, no mesmo ponto, fica preto.

### Harness do M11 (`OPENRAC_SOFT_GL`)

O frontend real passa a poder ser desenhado pelo soft GL: a opção
`OPENRAC_SOFT_GL` do CMake do port tira `renderer/gl/gl.cpp` e `shader.cpp` do
`openrac_renderer` e deixa o `openrac_renderer_360` com os `soft_*`. É o loop
de desenvolvimento do M11: cada shader da cena implementado no
`soft_shader.cpp` muda o frame do harness, comparável com o do OpenGL.

## Critério de saída

O mesmo do ADR-007: um nível do R&C1 desenhado corretamente, ≥ 30 fps estáveis.

## O caminho GPU: vulkan4xenon (2026-12-19, ADR-013)

A pilha foi validada no console: o título de teste da vulkan4xenon passou 570 de
570 checagens (`out/work/console-logs/vulkanlog/default.log`, exit 0), e o build
do 360 linka `libvulkan4xenon.a` quando `-DVULKAN4XENON_DIR` nomeia um clone.
Precedente completo: o Dusklight-xenon roda no console a 720p com MSAA pela
Aurora (backend vulkan4xenon).

**Donos do display.** A swapchain da vulkan4xenon é feita dos front buffers do
`xsdk_present` (`vulkan4xenon:src/swapchain.c`: um display, uma swapchain). A
nossa `rac::platform::Display` do 360 abre o mesmo `xsdk_present`, então no
caminho GPU só um dos dois pode ser dono da apresentação: o replay (Vulkan)
assume o display e a plataforma deixa de abri-lo nesse modo. O desenho em si
passa a ser um quad texturizado por frame (escala em hardware) e, depois, os
draws do `DirectRenderer` por Vulkan.

### Primeira fatia: o presente do quadro (2026-12-19, sessão 92)

- `tools/port-build/src/gl360/vk_present.{h,cpp}` desenha o quadro do replay:
  a textura `R8G8B8A8_UNORM` recebe o frame (bytes R,G,B,A por texel, de
  staging mapeado + `vkCmdCopyBufferToImage`) e um quad a amostra num sampler
  linear; o viewport e o scissor dinâmicos são o `shown_rect` do `soft_scale`
  (a forma de `picture_aspect`, centrada, lados pretos pelo clear do render
  pass).
- `present_gpu()`/`show_movie_gpu()` (`soft_present.cpp`) escolhem o caminho;
  `present_blank`/`present_movie_frame` (`vsync.cpp`) tentam a GPU primeiro e
  só abrem a `Display` da plataforma quando ela falha - nunca os dois.
- Os shaders são `present.vert/.frag` compilados para SPIR-V no host
  (`tools/build_shader_header.py`, header `present_shaders.h`); no console a
  vulkan4xenon compila o SPIR-V com a xost e o guarda no cache (pasta do jogo).
- O 360 liga isso com `OPENRAC_GPU_PRESENT` (padrão ON quando há
  `VULKAN4XENON_DIR`).
- Validado: o build do 360 linka, o harness do PC roda, o `xsc` do host aceita os
  dois shaders e, no console, o presente assumiu o display
  (`gpu present: 1280x720 through vulkan4xenon, 3 swapchain images`, com a xost
  compilando os shaders ali mesmo) sem fault e com a tela igual à anterior -
  a escala em software saiu do caminho. O raster do replay por Vulkan é o próximo
  passo.

### Fatia (b): o backend Vulkan de `openrac::gl` (2026-12-19, sessão 92)

O raster do replay na GPU exige uma implementação de `openrac::gl` sobre Vulkan,
como o `soft_gl.cpp` é a de software. O backend do próprio port
(`port/renderer/vulkan`, ~36 mil linhas) **não** serve para o 360: ele pede
Vulkan 1.3 (`apiVersion`, e recusa um dispositivo abaixo), volk e SDL, enquanto a
vulkan4xenon é Vulkan 1.0. Então o backend do replay é escrito de novo, só com o
que o caminho direto usa, e testado no PC sobre o Vulkan do host (lavapipe).

- `tools/port-build/src/gl360/vk_gl.{h,cpp}`: os entry points de `gl.h` que o
  `direct.cpp` chama, gravados como comandos Vulkan num único command buffer,
  submetido quando algo precisa do resultado (uma cópia, um readback, o fim do
  alvo). Objetos, estado fixo, pipeline (viewport/scissor dinâmicos, blend,
  profundidade, máscara), texturas com staging, samplers, buffers, VAOs,
  framebuffers e renderbuffers.
- A camada de shader pega o GLSL que o renderer monta (com os aliases de precisão) e o
  converte para GLSL de Vulkan: cada sampler ganha um binding, cada outro uniform vira um
  membro de um bloco de push constants com offset explícito (o mesmo nas duas etapas), e o
  corpo do shader fica intacto. O SPIR-V vem do compilador que o build fornecer
  (`set_glsl_compiler`): no PC o glslang do port (`vk_gl_glslang.cpp`); no console, o
  glslang-xenon (próximo passo). Sem compilador, um par registrado (`register_shaders`) serve.
- Teste `vk_gl` (`test_vk_gl.cpp`, opção `OPENRAC_VK_GL`): quad texturizado com a
  orientação certa, tint por uniform e scissor - **PASS** no lavapipe - e o **par direto do
  replay** (composto como o renderer o compõe) compila e linka pelo backend, com os seus
  uniforms achados nas duas etapas; o `vk_gl.cpp` também compila para `powerpc-xsdk-elf`
  contra os headers da vulkan4xenon.
- Teste `direct_vk`: o `DirectRenderer` real sobre o `vk_gl`, com os mesmos display lists do
  `test_direct_soft` (sprite, sprite texturizado, transferência de picture) e o quadro lido de
  volta da GPU - **todos os checks de pixel PASS**, iguais ao caminho em software. A GPU pediu
  o viewport de altura negativa (NDC do GL, y para cima), o deslocamento de profundidade
  (GL -1..1 → Vulkan 0..1) e blocos de push constants por etapa.
- Ainda falta: o compilador de GLSL no console (glslang-xenon), stencil, leitura de
  profundidade, instâncias/divisores, draws por índice, variantes de formato de framebuffer e
  de textura, e ligar o replay a este backend no lugar do `soft_gl`.
