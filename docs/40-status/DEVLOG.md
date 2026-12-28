# Devlog

## 2026-12-27 (sessao 94) — XDK D3D9 smoke compila (lane oficial XDK+Wine)

- Confirmado XDK real montado em `/media/gabriel/626ACFAE6ACF7CF3/Program Files (x86)` (XDK 21256 + VS2010 + WinSDK 7.0A).
- `d3d9_probe` (XDK puro) recompilado com XDK real: **OK** (`build-xdk-wine/d3d9_probe/d3d9_probe.xex`).
- `d3d9_gl_smoke` (backend `tools/port-build/src/gl360/d3d9_gl.{h,cpp}` + `test_direct_d3d9.cpp`) compilado/linkado/imagexex com XDK real: **OK** (`build-xdk-wine/d3d9_gl_smoke/d3d9_gl_smoke.xex`, copiado para `/tmp/opencode/d3d9_gl_smoke.xex`).
- Fixes para compilar no cl.exe/CRT do XDK (VS2010/C++03): `d3d9_gl.cpp` deixou de usar headers STL problemáticos no XDK (`<cmath>` via CRT), trocou `nullptr/auto/brace-init/raw string/using-alias` por C++03, e adicionou bind explícito dos PFNs de `openrac::gl`.
- `d3d9_gl.h` ajustado para C++03 (`namespace openrac { namespace d3d9_gl { ... } }`, `stdint.h`).
- Compat de build versionado em `tools/xdk-wine/compat/` (shim `cmath` + `renderer/gl/gl.h` compat C++03 para o XDK); `run.sh` monta automaticamente em `/xdk-compat`; `build.py` prioriza `/xdk-compat` e não injeta `port/renderer` (evita conflito com `renderer/math.h`).
- Readback implementado no backend D3D9 (XDK 360): `Resolve(D3DRESOLVE_RENDERTARGET0, ..., linearTexture, ...)` para `D3DFMT_LIN_A8R8G8B8` + `LockRect`; bytes big-endian `[A,R,G,B]`.
- Validação console: probe OK (`Direct3DCreate9 ok`, `CreateDevice ok (1280x720)`, `game:\d3d9_probe.log`); smoke D3D9 GL backend **PASS** (`center rgba=(255,0,0,255)`, `game:\d3d9_gl_smoke.log`).
- `tools/xdk-wine/run.sh` corrigido para montar compat de `tools/xdk-wine/compat` (path do repo).
- Smoke texturizado (`d3d9_gl_tex.xex`) validado no console: **PASS** (`center rgba=(255,0,0,255)`, `game:\d3d9_gl_tex.log`).
- Fixes: textura CPU-lockable em `D3DFMT_LIN_A8R8G8B8` com bytes `[A,R,G,B]` (360 big-endian); `d3d9_gl::present()`; smokes apresentam frame e saem limpos (sem loop infinito).
- Smokes mesh/scene (C++03, contrato direct renderer) no console: **scene PASS** (`rgba=(0,0,255,255)`). **mesh** leu `rgba=(0,255,0,255)` (texel verde válido da textura 2x2 do quad da frente) — depth/draw corretos; o FAIL era critério do teste (excluía verde). Critério corrigido.
- `d3d9_gl_levelmesh` (geometria real de shrubs do level_00 embutida) no console: desenhou forma branca arredondada sobre fundo azul (visual confirmado pelo usuário); log inicial deu FAIL por amostragem no centro (fundo), smoke v2 com 5 pontos enviado.

## 2026-12-15 · Sessão 1 — Fundação e referências Xbox 360

### Objetivo
Iniciar o projeto Rac360ForXenon: entender a plataforma Xbox 360 pelas referências
da comunidade e montar a documentação base.

### Fontes analisadas
- **libxenon** (`6be28d9`): SDK bare-metal, toolchain devkitxenon (GCC PPC com patch
  VMX128), drivers de Xenos/som/input/USB/rede/ATA/ISO9660/NAND. Saída é ELF32 para
  o Xell, sem empacotador XEX.
- **SDLx360** (`5846d46`): SDL 1.2 sobre o XDK oficial; D3D9, XAudio2, XInput,
  FakeGLX360.
- **libSDLXenon** (`61c35d3`): SDL 1.2 sobre libxenon; backends xenon de vídeo,
  áudio, joystick e thread.
- **XenonLibrary**: wiki de hardware (bootloaders 1BL–7BL, post codes, erros).
- **x360-sdk** (`b7a3f35`) e **xsdk** (`9e6de98`): SDK homebrew que gera XEX2 não
  assinado para RGH/JTAG, com toolchain GCC 15 PPC big-endian, kernel/XAM retail e
  camada GPU Xenos própria.
- **ps2-native** (docs de arquitetura e launcher, HEAD `4f0866e`): modelo de
  recompilação AOT de EE/IOP/VU + runtime HLE + launcher, com fluxo
  Importar → Preparar → Jogar. Referência conceitual do lado PS2.
- **ReXGlue** (HEAD `0a5135f`): recompilação XEX PowerPC → C++ para PC; referência
  da direção inversa e do runtime HLE de kernel/XAM/Xenos.

### Descobertas
- O alvo RGH/JTAG remove o problema de assinatura do XEX: `tools/elf2xex.py` do xsdk
  produz XEX2 não assinado que o loader retail aceita nesses consoles.
- Existe toolchain PPC big-endian open-source (xsdk/libxenon) suficiente para
  compilar o jogo no 360.
- Dois riscos estruturais: **endianness** (PS2 LE → Xenon BE) e **GS → Xenos**
  (rasterizador fixo → GPU com shaders).
- A organização `xsdk-project` no GitHub é de HPC científico, não do Xbox 360; a
  fonte correta é `xenosworks/xsdk`.

### Decisões
- ADR-001: alvo `.xex` em consoles RGH/JTAG.
- ADR-002: referências como cópias somente-leitura + `SOURCES.md`.

### Pendências
- Receber os repositórios de decompilação e ports do Ratchet & Clank.
- Decidir a trilha de preparação (AOT binária × port por código-fonte).

## 2026-12-15 · Sessão 2 — Análise dos repositórios do jogo

### Fontes recebidas e analisadas
- **OpenRAC** (`0b33c8e`): decompilação C do R&C + port nativo de PC; engine
  `port/` com runtime de memória no layout do PS2, `hostgen`, SDL3, renderer
  OpenGL/Vulkan, extrator, launcher Tauri e SDK de mods.
- **PS2Recomp** (`a25c97a`): recompilador MIPS R5900 → C++ (GPL-3.0) com runtime
  EE/IOP/VU0 e fluxo Ghidra.
- **psretrox** (`a7bd938`, 2024): protótipo de decomp/recomp e extrator de
  assets, ~1,3 mil linhas (CC BY-NC-SA 4.0).
- **ps2-native-recomp** (`be84718`): recompilador EE → C++ + runtime com
  GS/VU/IOP/IPU em WebGPU, AOT com cache em runtime (MIT).
- **bt3xbx** (`17bdd9c`): port do BT3 para `.xex` em RGH/JTAG via XDK, com guia
  de 7.280 linhas sobre endianness, GS, VU1, threads e deploy (AGPL-3.0).

### Descobertas
- O **bt3xbx** é o precedente mais direto: mesmo console, mesmo tipo de jogo e o
  mesmo problema PS2 LE → 360 BE, com método de detecção de visões e correções
  por formato documentados.
- O **OpenRAC** é o "lado do jogo" mais completo: decomp byte-a-byte + port com
  camada de plataforma isolável (SDL3) e renderer com backend Vulkan.
- O **ps2-native-recomp** e o **PS2Recomp** materializam a trilha AOT binária;
  o primeiro tem a arquitetura mais completa e validação diferencial da VU.
- A licença varia muito: MIT, GPL-3.0, AGPL-3.0 e CC BY-NC-SA. Isso condiciona o
  que pode ser derivado em cada caso.

### Decisões levantadas (ainda abertas)
- Base do port: OpenRAC × pipeline próprio sobre a trilha AOT.
- Toolchain de saída: xsdk (aberto) × XDK (usado pelo bt3xbx).
- Renderização: emular GS × reimplementar efeitos × gravar/redesenhar lotes.
- Endianness: adotar o método do bt3xbx como ponto de partida.

### Pendências
- Clonar as decomps por jogo (`rac1-decomp`, `rac2-decomp`) e mapear módulos.
- Fechar os ADRs de M2.

## 2026-12-15 · Sessão 3 — Base adicional: guia PS2 → Xbox 360

### Fonte recebida
- `diferencas_arquitetura_ps2_xbox360.txt` no diretório do projeto (S15): comparativo de hardware, sete pontos críticos de diferença, SDKs e documentação recomendada.

### O que foi feito
- Guia reconciliado com as fontes S01–S14 em `docs/10-arquitetura/DIFERENCAS-PS2-XBOX360.md`.
- Links citados verificados: **OXDK** (cross-compilação de projetos do XDK em Linux/macOS com clang + LLVM Xenon, exige o XDK do usuário), **PS2Tek** (documentação de hardware do PS2), além de xsdk, x360-sdk, libxenon, SDLx360, Xenia, PCSX2 e Free60.
- Novas referências registradas em `SOURCES.md` (S15–S22), incluindo OpenXeChain/SynthXEX, xenon-forge e openxbdm.

### Nuances corrigidas no guia
- A FPU do 360 não é IEEE "pura": arredonda add/mul para zero e não trata denormais em hardware (evidência do bt3xbx).
- OXDK não é um XDK; é um wrapper de cross-compilação.
- VMX128 do Xenon tem 128 registradores vetoriais.
- Xenon é in-order com SMT de 2 threads por núcleo.

### Próximo
- Planejamento final e redação dos ADRs de arquitetura.

## 2026-12-15 · Sessão 4 — Decomps do OpenRAC

### Fontes
- `rac1-decomp` (`f911d6e`, GPL-3.0)
- `rac2-decomp` (`c1fb081`, GPL-3.0)
- `rac3-decomp` (`d1b8273`, GPL-3.0, espelho de git.openrac.dev)

### Descobertas
- As três são matching decompilations em C do executável de boot e das overlays/fases, com toolchain original SN ProDG/ee-gcc.
- Os relatórios dos commits fixados marcam 100%: R&C1 5.118 funções / 3,7 MB, R&C2 8.527 / 5,5 MB, R&C3 16.595 / 7,5 MB.
- O jogo é boot ELF + overlays por fase; o port do OpenRAC usa `hostgen` para casar as duas coisas.
- Isso reduz muito o risco R07 (completude da decomp) e fortalece a trilha por código-fonte do ADR-003.

### Próximo
- ADRs de M2 e planejamento final.

## 2026-12-15 · Sessão 5 — Planejamento final e ambiente

### Contexto novo
- O trabalho será executado em **Linux Mint** (base Ubuntu LTS; versão exata a confirmar).

### O que foi produzido
- `docs/10-arquitetura/AMBIENTE-LINUX-MINT.md`: pacotes, toolchains, espaço e pontos de atenção.
- `docs/50-decisoes/ADR-004..008` (propostos): base do port, toolchain de saída, endianness, renderização e licença.
- `ROADMAP.md` refinado em M0–M20 com critérios de saída.
- `STATUS.md` atualizado.

### Resumo do plano final
- Trilha híbrida com prioridade no código-fonte do OpenRAC; AOT binária como complemento.
- Saída por xsdk (PowerPC big-endian) + XEX2 não assinado para RGH/JTAG.
- Modelo big-endian explícito e conversores por formato.
- Spike de renderização antes de escolher entre renderer de alto nível e replay do GS.
- Licença do produto proposta: GPL-3.0.

### Pendente
- Aprovação dos ADRs pelo mantenedor.
- Preparar o ambiente Linux Mint.

## 2026-12-15 · Sessão 6 — Aprovação do plano

### Decisões
- **ADR-004 a ADR-008 aprovados** pelo mantenedor em 2026-12-15. M2 concluído.
- **Escopo travado:** Ratchet & Clank 1 primeiro; R&C2 e R&C3 depois, com o mesmo pipeline.
- **Host confirmado:** Linux Mint 22.2 "Zara" (base Ubuntu 24.04 LTS), máquina `remux-server`.

### Consequências
- O roadmap passa a valer: próximo marco é M3 (ingestão de ISO).
- O ambiente pode ser preparado no Mint 22.2 (toolchain xsdk + dependências do port).
- A implementação exige sair do Plan mode.

## 2026-12-15 · Sessão 7 — Mecanismo de preservação de estado

### Objetivo
Tornar o handoff entre sessões e agentes confiável.

### O que foi feito
- `STATUS.md` com bloco **Handoff** (estado, próximo passo, bloqueio, ambiente).
- `PENDENCIAS.md` com itens identificados (P01–P06).
- `TEMPLATE-SESSAO.md` com checklist e modelos de devlog/handoff.
- `tools/fetch-references.sh` para restaurar as referências nos commits fixados.
- `references/README.md` local e `.gitignore` ajustado para versionar só o README.
- `AGENTS.md` atualizado (estrutura e regra 6).

### Descobertas
- `references/` fica fora do git; sem script, os clones de `/tmp` se perdem e o
  handoff dependeria de re-clone manual.

### Pendências
- P01–P06 em `PENDENCIAS.md`.

## 2026-12-15 · Sessão 8 — M3: ingestão da ISO PAL v2.00

### Objetivo
Identificar a ISO do usuário e gerar um manifesto de identidade.

### O que foi feito
- `tools/ingest_iso.py`: lê o PVD do ISO 9660, encontra o `SYSTEM.CNF` na raiz,
  extrai `BOOT2`, `VER` e `VMODE`, deriva serial/região e calcula crc32, md5,
  sha1 e sha256 numa única passada.
- Executado sobre `ISO/Ratchet & Clank (Europe) ... (v2.00).iso`.

### Resultado
- Serial `SCES_509.16`, VER 2.00, VMODE PAL, volume `RATCHETANDCLANK`.
- Tamanho 4.214.784.000 bytes.
- crc32 `e417c4b2`, md5 `32b8347b…`, sha1 `ef304c64…`, sha256 `0f18a6c8…`.
- Todos batem com a identidade PAL v2.00 registrada no `game.json` do OpenRAC.

### Pendências
- P02 e P03 fechadas. Próximo: M4 (matching ISO ↔ decomp ↔ assets).

## 2026-12-15 · Sessão 9 — M4: matching ISO ↔ decomp

### Objetivo
Identificar a versão do jogo e a decomp correspondente a partir da ISO, sem
depender de `references/` em tempo de execução.

### O que foi feito
- `data/discs.toml`: 9 identidades conhecidas (R&C1–3) com serial, região, versão,
  tamanho, crc32/md5/sha1/sha256 e a decomp fixada. Derivada dos `game.json`
  públicos do OpenRAC, com proveniência no cabeçalho.
- `tools/match_disc.py`: casa o manifesto de ingestão pelo hash mais forte
  (sha256 > sha1 > md5 > crc32+size) e grava `out/match/<id>.json`.

### Resultado
- `SCES_509.16` casou por sha256 com `rac1-pal` (Ratchet & Clank, PAL v2.00),
  decomp `rac1-decomp @ f911d6e4b971`.

### Pendências
- Próximo: M5 (extração do boot ELF, overlays e assets).

## 2026-12-15 · Sessão 10 — M5: extração (parcial)

### Objetivo
Extrair boot ELF, overlays e assets da ISO sem modificá-la.

### O que foi feito
- `tools/extract_iso.py`: percorre o ISO 9660, calcula sha256 de cada arquivo, grava manifesto e extrai por glob (`--include`) ou tudo (`--all`), com checagem de espaço livre.
- Executado na ISO PAL v2.00.

### Descoberta
- O ISO 9660 do disco tem só 3 arquivos: `SYSTEM.CNF`, `SCES_509.16` (boot ELF, 1.388.100 bytes) e `IOPRP243.IMG` (264.449 bytes).
- O restante do jogo está num TOC próprio do R&C (tabela de níveis e grupos de assets, cabeçalho no LBA 1500), como mostra o extrator do OpenRAC (S10).

### Resultado
- Os 3 arquivos do ISO 9660 extraídos em `out/extract/rac1-pal/files/` com hashes no manifesto.
- Conteúdo do TOC ainda não extraído.

### Pendências
- P07: parser do TOC do R&C para listar/extrair níveis e assets.

## 2026-12-15 · Sessão 11 — M5: mapa do TOC

### Objetivo
Ler o TOC próprio do R&C (LBA 1500) e mapear grupos globais e níveis.

### O que foi feito
- `tools/rac_toc.py`, portado do extrator do OpenRAC (MIT): valida o cabeçalho do TOC, percorre a tabela de grupos globais, a tabela de 19 níveis e os cabeçalhos de nível (faixas data/gameplay_ntsc/gameplay_pal/occlusion, bindata, músicas e cenas de áudio/WAD).
- Executado na ISO PAL v2.00; mapa em `out/toc/rac1-pal.json`.

### Resultado
- 1.581 referências globais, ~3,03 GB com tamanho conhecido.
- 19 de 19 níveis presentes.

### Pendências
- P07 segue em andamento: falta a extração dos dados referenciados.

## 2026-12-15 · Sessão 12 — M6: setup da decomp (em andamento)

### Objetivo
Reconstruir o executável retail a partir da decomp, como validação da base de código.

### O que foi feito
- Área de trabalho em `out/work/rac1-decomp` (cópia do clone de referência, 72 MB).
- `baserom/`: `SCES_509.16` extraído da ISO e a ISO por **hardlink** (`SCES_509.16.iso`), sem duplicar 4,2 GB.
- Toolchains originais clonadas: SN Systems ProDG 3.01 e PS2 SDK 2.4.
- Imagem `ghcr.io/lynder063/rac1-build:latest` baixada no Docker.
- `python3 tools/overlays.py dump`: 19 níveis extraídos para `baserom/overlays`.
- `tools/setup_asm.sh` em execução em background (regenera o disassembly `asm/`).

### Ambiente
- Linux Mint 22.2, Docker e Wine presentes; usuário no grupo docker.
- Toolchain xsdk (saída 360) ainda não instalada (P01).
- A imagem publicada no GHCR não traz `patch`; o setup do front-end C exigiu `apt-get install patch` numa execução avulsa do contêiner. O Dockerfile do repo já instala `patch`, então um rebuild local da imagem resolve de vez.

### Pendências
- `setup_asm`, `setup_compilers` e front-end C concluídos; `build_sn.sh` em execução.
- P08: extração crua do TOC adiada.

## 2026-12-15 · Sessão 13 — M6 concluído: a decomp reproduz o retail

### Resultado
- `build_sn.sh` terminou com sucesso:
  - 1.248 funções decompiladas auditadas, **todas exatas em tamanho e bytes** (0 divergências);
  - toda função no endereço retail;
  - `check_image.py`: **0 bytes diferentes** da imagem retail fora (e dentro) das funções decompiladas.

### Notas
- O sha256 do arquivo `build-sn/rac1.elf` difere do `baserom/SCES_509.16` (layout de seções/símbolos), mas a comparação válida é por seção carregada, feita pelo `check_image.py`.
- O `patch` ausente na imagem do GHCR foi contornado com instalação avulsa no contêiner.

### Pendências
- M7 (contrato de plataforma e runtime 360) e P01 (toolchain xsdk).
- P08: extração crua do TOC adiada.

## 2026-12-15 · Sessão 14 — Preparação da run longa

- Recomendado reiniciar a sessão antes da run de ~7 h sem supervisão: contexto grande, e o handoff nos documentos permite retomar.
- Criado `docs/40-status/PLANO-RUN-2026-12-15.md` com passos, checkpoints e critérios de parada da P01 (toolchain xsdk + título de teste + XEX).
- Pacotes da toolchain já presentes no Mint 22.2; falta só `libisl-dev` (opcional, o GCC compila sem ISL).
- M6 concluído e publicado em `a98f919`.

## 2026-12-15 · Sessão 15 — P01: toolchain xsdk construída e validada

### Objetivo
Executar `docs/40-status/PLANO-RUN-2026-12-15.md` em modo autônomo: toolchain xsdk,
validação do compilador, `libxsdk.a` + título de teste e empacotamento XEX.

### O que foi feito
- Ambiente conferido: gcc, g++, make, flex, bison, makeinfo, patch, wget, xz, curl,
  docker, wine, cmake 3.28.3, ninja, python 3.12.3; 4 núcleos; ~9,6 GB livres.
- Referências já presentes em `/tmp/opencode/refs` (sem precisar rodar
  `tools/fetch-references.sh`); o clone do xsdk foi copiado para `out/work/xsdk`.
- Descoberto que `~/xsdk-gcc` já existia: `powerpc-xsdk-elf-gcc (GCC) 15.3.0`,
  construído em 2026-12-12. Os documentos o davam como pendente (P01).
- Hello world compilado para objeto: `ELF 32-bit MSB, PowerPC`, `Flags: 0x100,
  xsdk call` — big-endian confirmado com `file` e `readelf`.
- O link de um hello world puro com newlib não fecha (`undefined reference to
  _start`, `sbrk`, `write`, `pthread_setcancelstate`…): o runtime do console vem do
  `libxsdk.a`, então a validação de link precisa de um título/sample do xsdk.

### Descobertas
- A build do xsdk parou em `tests/doloop_check.c`: o GCC instalado não termina
  laços contados em `bdnz`, exigido pelo `gcc-xsdk.patch` atual
  (`rs6000_preferred_doloop_mode`). A árvore de código GCC foi re-extraída hoje
  porque o hash do patch mudou desde 12/12, mas as stamps `.done` impediam a
  recompilação: a toolchain instalada é mais antiga que o xsdk pinado.
- `tools/elf2xex.py` não existe em `tools/` do projeto; o empacotador está no
  clone do xsdk (`out/work/xsdk/tools/elf2xex.py`).

### Decisões
- Usar o clone de `/tmp/opencode/refs/xsdk` como origem (`references/` só tem o
  README e notas).
- Reconstruir a toolchain no prefixo padrão (`~/xsdk-gcc`) em vez de manter a de
  12/12, que não passa no check do SDK pinado. A árvore de build antiga foi
  **movida** para `~/xsdk-gcc-work/build.pre-20261215` (nada apagado).

### Resultado
- Toolchain reconstruída com sucesso (07:32, log em
  `/tmp/opencode/xsdk-toolchain-rebuild.log`): binutils 2.47, GCC 15.3 stage 1,
  newlib 4.6, GCC 15.3 C/C++; os dois checks finais do `build.sh` passam.
- `powerpc-xsdk-elf-gcc (GCC) 15.3.0` em `~/xsdk-gcc`.
- `make -j4` em `out/work/xsdk`: **exit 0**. `libxsdk.a` e todos os títulos de
  teste/probes foram gerados; `build/check/doloop_check.o` agora termina o laço
  em `bdnz` (era o que faltava).
- `build/xsdk_test.elf`: `ELF 32-bit MSB executable, PowerPC`, big-endian, estático.
- `build/xsdk_test.xex`: header começa com o magic `XEX2` (`5845 5832`), gerado
  pelo `tools/elf2xex.py` do xsdk.
- Espaço: ~3,9 GB livres (99% do disco). A árvore antiga de build (~5,5 GB, P10)
  pode ser apagada pelo usuário para recuperar espaço.

### Próximo passo exato
M7 (contrato de plataforma e runtime 360), conforme `STATUS.md` e `ROADMAP.md`.

### Pendências
- P09 aberta: definir se o `elf2xex.py` é vendorizado em `tools/` ou referenciado
  do xsdk.
- P10 aberta: árvore de build antiga em `~/xsdk-gcc-work/build.pre-20261215`.

## 2026-12-15 · Sessão 16 — M7.1: contrato de plataforma (fundação)

### Objetivo
Iniciar o M7: API portátil de memória, threads, I/O, tempo, log, vídeo, áudio e
input; implementação PC para testes e 360 mínima sobre o xsdk. Plano em
`docs/40-status/PLANO-M7-2026-12-15.md`.

### O que foi feito
- Mapeada a camada `port/platform/` do OpenRAC (contrato de referência do ADR-004):
  janela, áudio, relógio/`FramePacer`, pad DualShock 2, input, GPU driver.
- Criado `platform/` no projeto com o contrato `rac::platform`:
  - `time.h` (relógio monotônico, sono, taxa de campo PAL/NTSC, `FramePacer`);
  - `thread.h` (thread com opções de console: hardware thread, prioridade, pilha);
  - `memory.h` (alocação alinhada, estatísticas, orçamento de 32 MB do jogo × memória física);
  - `file.h` (arquivo com leitura/escrita/seek/tamanho);
  - `log.h` (log por nível).
- Implementações PC (`src/pc/`) e Xbox 360 (`src/xbox360/`) sobre xsdk/newlib
  (`clock_gettime`, `nanosleep`, pthreads + `xsdk_thread_place`,
  `xsdk_log_write`); o que é comum fica em `src/shared/`.
- Testes em `platform/tests/` (relógio falso do pacer, alocador, arquivo,
  thread, log).
- Título de fumaça `platform/title/main.cpp` empacotado em XEX.

### Resultado
- PC: `cmake -S platform -B platform/build && cmake --build platform/build` ok;
  `ctest`: 1/1 teste passou.
- 360: build com o toolchain do xsdk ok
  (`platform/build-360/platform_title.xex`, 606 KB, header `XEX2`, ELF
  big-endian PowerPC).
- `unsigned __int128` não existe no PowerPC de 32 bits: o pacer passou a usar
  aritmética de 64 bits (as taxas são frações pequenas).

### Próximo passo exato
M7.2 (vídeo/apresentação com `xsdk/display.h` + `xsdk/present.h`) e M7.3/M7.4
(áudio e input); depois testar `platform_title.xex` no console (P11).

### Pendências
- P11: `platform_title.xex` ainda não rodou no console nem no emulador.
- O build 360 depende do clone do xsdk em `out/work/xsdk` (com `build/libxsdk.a`),
  que é efêmero: refazer o build do xsdk quando `out/` for limpo.

## 2026-12-15 · Sessão 17 — M7.2/M7.4: vídeo e input

### Objetivo
Continuar o M7: contrato de vídeo/apresentação e de input, com PC (testes) e 360.

### O que foi feito
- `video.h`: `Display` (front buffer por frame, `begin`/`present`) e `Frame`
  (pixels ARGB, pitch, `clear`).
  - 360: `xsdk_present_open` (720p, 2 buffers, 1 vblank), `xsdk_present_begin`/
    `xsdk_present_pixels`/`xsdk_present_end`, `xsdk_present_close`.
  - PC: buffer linear em memória, para os testes; nada é mostrado.
- `input.h`: `PadState` neutro (botões `PadButton`, sticks, gatilhos) e
  `read_pad(port)`.
  - 360: `XamInputGetState` mapeado para o pad neutro.
  - PC: sem controle, todo port lê desconectado.
- Testes novos (`test_video`, `test_input`) e título de fumaça ampliado: mostra
  60 frames com cor variável e sai no Back.

### Resultado
- PC: build ok e `ctest` 1/1 passando.
- 360: build ok; `platform/build-360/platform_title.xex` regenerado (header
  `XEX2`).

### Próximo passo exato
M7.3: áudio (`xsdk/audio.h`) e depois testar o título no console/Xenia (P11).

### Pendências
- P11 segue aberta: o XEX ainda não rodou em console nem emulador.

## 2026-12-15 · Sessão 18 — M7.3: áudio

### Objetivo
Fechar o contrato de áudio do M7 com implementação PC (teste) e 360.

### O que foi feito
- `audio.h`: `AudioOutput` (48 kHz, estéreo, s16 intercalado) com `open`,
  `queue` (devolve quantos frames caberam) e `queued_frames`.
- 360: `xsdk_audio_open`/`xsdk_audio_next_frame`/`xsdk_audio_queue_frame`/
  `xsdk_audio_close`; o estéreo vai no par frontal dos 6 canais float, os outros
  quatro em silêncio; `queued_frames` = frames enviados − `played` das estatísticas.
- PC: fila em memória, nada tocado (para os testes).
- Teste `test_audio` e título de fumaça com um tom de meio segundo.

### Resultado
- PC: build ok, `ctest` 1/1 passando.
- 360: build ok; `platform_title.xex` regenerado (header `XEX2`).
- Aviso `-Werror=deprecated-enum-enum-conversion` nos índices de canal do xsdk
  (enums anônimos diferentes): resolvido nomeando-os como `int`.

### Próximo passo exato
M7.5: documentar o runtime do xsdk (start-up, threads, log, filesystem) e testar
o título no console RGH/JTAG ou no Xenia (P11).

### Pendências
- P11: o XEX ainda não rodou em console nem emulador.

## 2026-12-15 · Sessão 19 — Identificação do build no log

### Objetivo
Tornar um log lido no console atribuível ao binário que o gerou: o xsdk grava o log ao lado do
`.xex` executado, sem identificação do conteúdo.

### O que foi feito
- O título de plataforma registra na primeira linha: nome, title ID e build
  (`commit[-dirty]-AAAA-MM-DD HH:MM`, UTC), definido pelo CMake em `RAC_PLATFORM_BUILD`.
- `-dirty` quando a árvore tem mudanças não commitadas.

### Resultado
- PC: `ctest` 1/1; 360: XEX regenerado com o carimbo embutido (ex.: `203e43d-dirty-2026-12-15 19:32`).

### Pendências
- P11 segue aberta: o XEX ainda não rodou em console nem emulador.

## 2026-12-15 · Sessão 20 — Primeira execução no console (P11)

### Objetivo
Rodar `platform_title.xex` no console RGH/JTAG e ler o log.

### Resultado
- O título executou: log aberto em `game:\platform_title.log`, carimbo de build
  presente, memória (32 MB do jogo / 512 MB da máquina), pacer PAL, alocação
  alinhada, thread, round trip de arquivo (`platform`), display `1280x720` escalado
  para saída 1080p.
- **Travou no primeiro frame:** `assertion "stream && dword_count <=
  OVERFLOW_SCRATCH_DWORDS" failed: file "src/gpu.c", line 441, function:
  reserve_stream`, exit signal 6 (status 134).
- O worker reportou hardware thread `-1`.

### Descobertas
- O `Display::open` chamava `xsdk_present_open` sem `xsdk_gpu_open` antes: o
  stream da GPU é nulo e a apresentação estoura a asserção. Os samples do xsdk
  tomam a GPU primeiro (`xsdk_gpu_open`).
- `Thread::join` apagava o registro de start antes de `hardware_thread()` poder
  lê-lo.

### Correções
- `Display::open` (360): `xsdk_gpu_open` antes do present, com `xsdk_gpu_close`
  se o present falhar.
- `Thread` (360): a hardware thread observada é guardada no estado no `join`.

### Pendências
- P11: copiar o novo `platform/build-360/platform_title.xex` ao console e rodar
  de novo; o log desta execução está em `out/work/console-logs/platform_title.log`.

## 2026-12-15 · Sessão 21 — M7 validado no console

### Resultado
- 2ª execução de `platform_title.xex` no console RGH/JTAG, sem crash:
  - hardware thread `0` (correção do join confirmada);
  - `display 1280x720`, **60 frames mostrados** (tela piscou em cores);
  - **2048 frames de tom** enfileirados (bip audível);
  - `platform: done` e `exit: status 0`.
- P11 fechada.

### Descoberta
- O carimbo de build era fixado no *configure* do CMake: duas execuções de
  binários diferentes saíram com o mesmo `203e43d-dirty-2026-12-15 19:32`.
- Corrigido: `cmake/build_stamp.cmake` gera um `build_stamp.cpp` a cada build
  (alvo `rac_build_stamp`), com commit, `-dirty` e hora UTC. Ex.:
  `c637023-dirty 2026-12-15 19:50:02 UTC`.

### Próximo passo exato
M8: modelo big-endian do ADR-006 e os conversores por formato.

### Pendências
- P09 (elf2xex no projeto) e P12 (pasta de jogo com default.xex) seguem abertas.

## 2026-12-15 · Sessão 22 — M8.1: memória do guest

### Objetivo
Iniciar o M8 (endianness, ADR-006): a camada de acesso explícito à memória do PS2.

### O que foi feito
- `guest_memory.h` (header-only, namespace `rac::guest`):
  - load/store de 16/32/64 bits na ordem do guest (little-endian), com e sem sinal,
    floats/doubles por bits, acesso não alinhado permitido (o EE permite);
  - visões parciais do ADR-006: `low16`/`high16`/`low32` (o `PS2_LOW`/`PS2_LD64` do
    bt3xbx);
  - bitfields explícitos sem C bitfield: `bits`, `set_bits`, `signed_bits`.
- `test_guest_memory` e checagem correspondente no título de plataforma (PPC).
- Plano do M8 em `docs/40-status/PLANO-M8-2026-12-15.md`.

### Resultado
- PC: `ctest` 1/1 passando (91 checagens no total).
- 360: título compila e linka; o log do console passa a mostrar
  `guest word 12345678 ... 1.0f as 3F800000`.

### Próximo passo exato
M8.2: conversores por formato na ingestão, quando os assets do R&C estiverem
extraídos e o port em andamento (P13); até lá, M8.4 (permutações e visões) conforme
o código do jogo precisar.

### Pendências
- P13: o critério de saída do M8 depende do port (M10+).

## 2026-12-15 · Sessão 23 — M9.1: camada ps2float

### Objetivo
Iniciar o M9 (float do PS2): aritmética com o arredondamento do EE, já que o Xenon
arredonda add/mul para zero e não trata denormais em hardware (ADR-006, ponto 6).

### O que foi feito
- `ps2float.h` (header-only, `rac::ps2float`): `round_f32` explícito por bits
  (nearest, ties to even, overflow → infinito, subnormais com modo
  `Keep`/`FlushToZero`), `add`, `sub`, `mul`, `div`, `sqrt`, conversão de bits e
  predicados (`is_nan`, `is_inf`, `is_denormal`).
- add/sub/mul são exatos: o resultado em double (≤ 48 bits) é arredondado uma vez.
  div/sqrt ficam documentados como possível duplo arredondamento (P14).
- Tabela de vetores conhecidos (calculada independentemente) usada no teste do PC
  e no título do console; no PC, comparação extra com a aritmética nativa IEEE.
- `test_ps2float`.

### Resultado
- PC: `ctest` 1/1 passando (vetores, arredondamento, subnormais, overflow, NaN/inf).
- 360: título compila e linka; o log do console mostra
  `ps2float tie 3F800000 (want 3F800000), overflow 7F800000 (want 7F800000)`.

### Pendências
- P14: modo padrão de denormais, NaN e arredondamento de div/sqrt do EE.
- P13 segue: conversores por formato dependem do port.

## 2026-12-15 · Sessão 24 — Runtime do xsdk documentado

### O que foi feito
- `docs/10-arquitetura/RUNTIME-XSDK.md`: start-up (`xsdk_start`), encerramento
  (`_exit`), threads (pthreads + 6 hardware threads), memória (heap e
  `xsdk_gpu_alloc`), filesystem (`game:`/`hdd:`/`usb:`/`mu:`/`dvd:`), log,
  tempo, GPU/display, áudio e input, tudo tirado do código do xsdk e do
  `docs/GUIDE.md` do clone de referência.

### Resultado
- Documentação do runtime que o port e o contrato `rac::platform` usam; sem
  mudanças de código.

### Próximo passo
O que resta do roadmap depende do port: M8.2 (conversores por formato) precisa
dos assets extraídos e do código do jogo, e M10 (spike de renderização) precisa
do console para medir frames.

## 2026-12-15 · Sessão 25 — Extração crua do TOC (P08)

### Objetivo
Extrair do ISO o conteúdo que o mapa do TOC referencia, sem modificar o disco.

### O que foi feito
- `tools/extract_toc.py`: lê o mapa de `rac_toc.py` e copia cada referência com tamanho conhecido do ISO para uma árvore (`global/<grupo>/<n>.bin`, `level<NN>/<range>.bin`, `level<NN>/bindata/<n>.bin`), com SHA-256 por arquivo num `manifest.json`. Opções `--only`, `--dry-run`; aborta com menos de 3 GB livres.

### Resultado
- 833 referências extraídas: **3.391.631.648 bytes** (~3,2 GiB) em 3m37s; 5.972 referências sem tamanho puladas (P15).
- Hash de um arquivo conferido de forma independente contra o manifesto.
- Curiosidade: `global/irx[0]` começa com o magic `WAD`, não é um IRX solto.
- Espaço em disco: ~8,2 GB livres.

### Próximo passo
Tipar os formatos do TOC (WAD, texturas, modelos) para os conversores do M8.2; dar tamanho às referências só-LBA (P15).

## 2026-12-15 · Sessão 26 — Inventário dos arquivos do TOC

### O que foi feito
- `tools/survey_toc.py`: classifica por assinatura os arquivos do manifesto de `extract_toc.py` e grava `out/toc/asset-survey.json` (formato, arquivos, bytes, exemplos; desconhecidos listados com os primeiros bytes).

### Resultado (3,39 GB extraídos)
| formato | arquivos | tamanho |
|---|---|---|
| mpeg (vídeos) | 84 | 2,94 GB |
| level_data (ranges de nível) | 19 | 328 MB |
| wad (contêineres "WAD"+versão) | 479 | 55 MB |
| desconhecido | 116 | 47 MB |
| vagp (áudio VAG do PS2) | 122 | 23 MB |
| 2fip (fontes?) | 13 | 0,8 MB |

### Próximo passo
Portar o parser de WAD do extrator do OpenRAC (MIT) para listar/extrair os sub-assets dos 479 contêineres, e tipar o formato de nível a partir da decomp.

## 2026-12-15 · Sessão 27 — Descompressão WAD e expansão

### O que foi feito
- `tools/wad.py`: o descompressor WAD do jogo (header "WAD" + tamanho, pacotes LZO-like, skip de bloco de 0x2000), portado do extrator do OpenRAC (MIT, créditos no arquivo).
- `tools/test_wad.py`: os 6 vetores do teste de referência (streams vazios, literais, matches curtos/médios/extensos, match distante, skip de bloco, streams inválidos) — todos passam.
- `tools/expand_wad.py`: descomprime os WAD do manifesto de extração para `out/extract/rac1-pal/wad/` com manifesto SHA-256.

### Resultado
- **479 WAD descomprimidos, 0 falhas**: 55.365.632 → 158.850.820 bytes.
- Inventário do expandido: 340 arquivos `2FIP` (41 MB), 138 desconhecidos (116 MB), 1 level_data.

### Próximo passo
Tipar `2FIP` e os desconhecidos (P16), com os parsers do OpenRAC/decomp; depois os conversores do M8.2.

## 2026-12-15 · Sessão 28 — Conversor PIF → PNG

### O que foi feito
- `tools/pif.py`: lê um PIF ("2FIP", largura +8, altura +0xC, formato +0x10 = 0x13 PSMT8, CLUT CSM1 em +0x20, pixels em +0x420), aplica a ordem CSM1 da paleta (bits 3 e 4 trocados) e o alpha do PS2 (0..0x80 → 0..0xFF), e escreve PNG RGBA. Modo único e em lote (`--manifest`).
- `tools/test_pif.py`: 4 testes (CSM1, paleta/pixels com alpha, header do PNG, recusa de PIF inválido).

### Resultado
- 340 PIF convertidos para `out/extract/rac1-pal/png/` (13 MB): 208 de 256x256, 90 de 512x512, além de 512x128, 256x512 etc.
- Os 138 arquivos ainda desconhecidos ficam para tipar (P16).

### Próximo passo
Tipar os 138 desconhecidos (P16) e o formato dos dados de nível (magic 80000000), a partir da decomp.

## 2026-12-15 · Sessão 29 — PIF com cabeçalho e varredura dos desconhecidos

### O que foi feito
- `pif.py`: `find_pif` procura o `2FIP` nos primeiros 0x1000 bytes quando ele não está no início (alguns arquivos têm um cabeçalho pequeno antes da imagem); o offset vai para o manifesto. Teste novo (PIF em 0x50).
- Varredura dos desconhecidos por magics conhecidos nos primeiros 0x1000 bytes.

### Resultado
- 346 PIF convertidos no total (340 no início + 6 em 0x50); 133 arquivos seguem sem magic reconhecido (~115 MB).
- `global/irx/000.bin` esconde um WAD aninhado em 0xC0: descomprime para 851.968 bytes, quase todo zeros com 14 KB de dados a partir de 0xAA1E8 (sem strings) — não são módulos IRX reconhecíveis; anotado, sem conclusão.

### Próximo passo
Tipar os 133 restantes exige as structs da decomp (P16) — depende de trazer o código do jogo para o projeto.

## 2026-12-15 · Sessão 30 — ADR-009: backend 360 do port

### Decisão
- ADR-009 aceito: o backend 360 implementa a interface `openrac::platform` do upstream; `rac::platform` fica como camada de baixo nível. P17 fechada.
- Registrado P18: no spike do M10, avaliar o caminho Vulkan/vkgl do port sobre o vulkan4xenon (subconjunto de Vulkan 1.0 sobre a camada GPU do xsdk, com precedente no dusklight-xenon) em vez de um backend Xenos escrito do zero.

### Notas
- A falta de OpenGL não é resolvida pela decisão: o renderer é avaliado no ADR-007/M10.
- O modelo de memória de 4 GB do port continua sendo o maior risco para o 360 (32-bit, 512 MB).

## 2026-12-15 · Sessão 31 — Documentação do vulkan4xenon e experimento de memória

### O que foi feito
- `SOURCES.md`: S26 vulkan4xenon, S27 SDL-xenon, S28 FAudio-xenon, S29 dusklight-xenon, S30 aurora-xenon (consultados pelo README do xsdk, não clonados).
- `BACKEND-360-DO-PORT.md`: seção do renderer sem OpenGL (pilha vkgl → Vulkan → vulkan4xenon → xsdk → Xenos, a avaliar no M10/P18) e seção do experimento de memória.
- Experimento: compilei `runtime/memory.cpp` e `runtime/guest.cpp` com o g++ do xsdk para `powerpc-xsdk-elf`.

### Descobertas
- `gaddr` é `uint32_t`; a tradução está centralizada em `G()`/`GADDR()` e em `memory.cpp`.
- RAM do jogo é 32 MB (cabe no 360), mas o runtime depende de `mmap`/`VirtualAlloc`, `execinfo.h` e sinais, e usa typedefs de `__int128`, que o PPC 32-bit não tem.
- Viável em princípio, não provado: o protótipo é um `G()` por janelas com testes.

### Próximo passo
Protótipo de tradução de endereço por janelas (32-bit) sobre o contrato `rac::platform`, com testes no PC e checagem no título do console.

## 2026-12-15 · Sessão 32 — Protótipo de memória por janelas (32-bit)

### O que foi feito
- `guest_window.h`/`guest_window.cpp` (`rac::guest::GuestWindow`): janelas de endereços do guest em memória do host, com aliases (mesmo host, endereços diferentes), tradução com uma comparação sem overflow, e rejeição de janelas vazias, sobrepostas ou que dão a volta.
- `test_guest_window`: mapa do PS2 em 32 bits (RAM 32 MB, alias uncached, registradores da EE, scratchpad, região do port), última posição da janela, endereço de fora, tabela cheia.
- O título do console imprime `windows mapped, alias shares, stray refused`.

### Resultado
- PC: `ctest` 1/1 (183 checagens); 360: título compila e linka.
- Um bug real do protótipo pego pelos testes: a checagem de wrap com base 0 estourava em 32 bits e recusava qualquer janela; corrigida com aritmética de 64 bits.

### Próximo passo
Medir o custo de `G()` checado e integrá-lo ao `guest.h` do port num ifdef, com shims de host (mmap/execinfo) para o runtime compilar no PPC.

## 2026-12-15 · Sessão 33 — Checagens da fundação no console (PPC)

### Resultado
- O `platform_title.xex` (build `4ed63f3-dirty`) rodou no console e o log bate com o PC nas três checagens novas:
  - `guest word 12345678 (want 12345678), 1.0f as 3F800000 (want 3F800000)` — memória do guest no host big-endian;
  - `ps2float tie 3F800000 (want 3F800000), overflow 7F800000 (want 7F800000)` — arredondamento explícito no PPC;
  - `windows mapped, alias shares, stray refused` — espaço de endereços por janelas em 32 bits.
- Também: hardware thread 0, display 1280x720, 60 frames, áudio enfileirado, `exit: status 0`.
- Log em `out/work/console-logs/platform_title-4ed63f3-dirty-2026-12-15_2002.log`.

### Conclusão
- O diferencial x86 × PPC do M8.3 está demonstrado para a fundação (memória, float, janelas). Os conversores por formato (P13) e os detalhes do FPU (P14) seguem abertos.

## 2026-12-15 · Sessão 34 — Dois modelos de float do EE comparados

### Descoberta
- O port já traz um modelo do FPU do EE (`port/common/ps2_float.h`, derivado do ReRAC e validado casando os bytes do jogo): ele **trunca** todo resultado e **zera denormais**. O nosso (`rac::platform::ps2float`) arredonda para o par mais próximo e mantém denormais.
- Comparação no mesmo vetor: iguais em valores comuns; divergem em tie (`above tie`: 3F800001 × 3F800000), underflow (`00001BE0` × `00000000`) e produto de denormal (`00000001` × `00000000`).

### Decisão
- O código do jogo usa o modelo do port; o nosso fica como referência IEEE para os testes da plataforma. O comportamento real do EE segue em P14.
- Documentado no cabeçalho de `ps2float.h` e em P14.

## 2026-12-15 · Sessão 35 — Sonda do runtime no PPC 32-bit

### O que foi feito
- `tools/ppc-probe/`: sonda reproduzível que compila `runtime/memory.cpp` e `runtime/guest.cpp` com o `powerpc-xsdk-elf-g++`, usando shims de compilação (`mmap`, `memfd_create`, `shm_open`, `MAP_NORESERVE`, `backtrace`) e um patch de fallback para `__int128` (`guest-int128.patch`).

### Resultado
- **0 erros** nos dois arquivos: o runtime do port compila para o PPC 32-bit com um patch mínimo.
- O que continua faltando é comportamento, não compilação: shims reais, o caminho de memória de 32 bits no `Memory::map_all` e o custo do `G()` checado (P19).

### Próximo passo
Implementar o caminho 32-bit do `Memory::map_all` usando janelas e medir o custo.

## 2026-12-15 · Sessão 36 — Análise do estudo de memória PS2 × 360

### O que foi feito
- Analisado `/home/gabriel/Documentos/ps2_to_xbox360_memory_runtime.md` (documento do usuário, fora do repositório) e registrado o que se aplica em `docs/10-arquitetura/BACKEND-360-DO-PORT.md`.

### Conclusões
- A tradução por máscara da seção 5A é a mesma ideia do `GuestWindow`, mas só é correta para os espelhos de RAM, depois de separar registradores, GS, scratchpad e a região do port; o nosso protótipo já faz essa checagem e recusa endereço não mapeado.
- Seções 4, 6 e 7 (mapa de regiões pequenas, conversão GS → texturas com cache por TBP, coerência de cache CPU ↔ GPU) são referência útil para o M10.
- O documento assume XDK/D3D9 e não trata do espaço de endereço de 32 bits.

## 2026-12-15 · Sessão 37 — Patch set 32-bit do runtime

### O que foi feito
- `tools/ppc-probe/patches/`: série versionada aplicada a uma cópia (o `port/` fica intacto):
  - `0001-guest-int128.patch`: fallback de `__int128` para o PPC 32-bit;
  - `0002-guest-windows.patch`: `G()`/`GADDR()` traduzem pelas janelas sob `OPENRAC_32BIT`;
  - `0003-memory-32bit.patch`: `Memory::map_all` em janelas (RAM e aliases na mesma memória do host) e acessos via `guest_at()`.
- `tools/ppc-probe/guest_windows.c`: a tabela de janelas em C (par do `GuestWindow` em C++).
- `probe.sh` aplica a série e compila `memory.cpp`, `guest.cpp` e `guest_windows.c`.

### Resultado
- PPC com `OPENRAC_32BIT`: **0 erros** nos três arquivos.
- Host 64-bit sem a definição: **0 erros** também (o patch não muda a semântica de 64 bits).
- Dois problemas reais pegos no caminho: a falta das declarações de `openrac_guest_map` e a sobrecarga const de `guest_at`.

### Próximo passo
Rodar o runtime 32-bit no console exige um título de teste que o integre (e os shims de host reais); medir o `G()` checado no PPC.

## 2026-12-15 · Sessão 38 — Título de teste do runtime 32-bit

### O que foi feito
- `tools/ppc-probe/title/probe_main.cpp`: exercita no console as janelas (RAM e aliases na mesma memória, scratchpad, região do port, endereço de fora recusado), `Memory::bytes`/`contains`, snapshot tirado/restaurado e `clear`.
- `tools/ppc-probe/build_title.sh`: aplica o patch set numa cópia, compila o título com o `libxsdk.a` já construído e empacota em `probe_title.xex` (XEX2, 1,8 MB).
- Stubs documentados para o que o probe não linka (stack pointer e estado de alocação do guest, ambiente, relatório de crash).

### Resultado
- `probe_title.xex` construído (ELF big-endian PowerPC + XEX2). Ainda **não rodou no console**.

### Próximo passo
Rodar `probe_title.xex` no console e devolver o log; depois medir o custo do `G()` checado no PPC.

## 2026-12-15 · Sessão 39 — Primeira execução do probe 32-bit no console

### Resultado
- `probe_title.xex` rodou no console: **12 PASS, 2 FAIL** (`a snapshot is put back`, `the snapshot's bytes came back`), `exit: status 1`.
- Causa: defeito do probe, não do runtime — ele passava um `openrac_guest_allocation_state` zerado ao `restore_snapshot`, que compara o estado salvo com o atual e recusa.
- Correção: o probe linka o `guest.cpp` real (estado de alocação e stack pointer de verdade) em vez de stub, com stubs mínimos para ambiente, crash e backtrace.

### Pendência
- Rodar de novo no console (P19).

## 2026-12-15 · Sessão 40 — Probe 32-bit: 14/14 no console

### Resultado
- `probe_title.xex` no console RGH/JTAG: **14 PASS, 0 FAIL**, `exit: status 0` (log em `out/work/console-logs/probe_title-14pass-2026-12-15_1849.log`).
- Confirmado em hardware real: janelas mapeadas, aliases da RAM compartilhando memória, endereço fora das janelas recusado, `Memory::bytes`/`contains`, snapshot tirado e restaurado com os bytes de volta, e `clear`.
- O defeito anterior era do probe (estado de alocação zerado), como registrado.

### O que foi acrescentado
- Um benchmark no probe: 2^20 leituras por `G()` (janela da RAM e a última janela) contra leitura direta, em ns, para medir o custo da tradução no PPC.

### Próximo passo
Rodar o probe novo no console e registrar os tempos; depois decidir se a tradução checada é rápida o bastante (P19).

## 2026-12-15 · Sessão 41 — Custo do G() medido no PPC

### Resultado (2^20 leituras, console)
- `G()` na janela da RAM: **23.577.484 ns** (~22,5 ns/leitura).
- Leitura direta: **2.230.175 ns** (~2,1 ns/leitura).
- `G()` na última janela: **46.061.795 ns** (~43,9 ns/leitura).

### Análise
- A tradução custava ~10× a leitura direta (e ~20× no pior caso) porque era uma função de outro arquivo, sem inlining, varrendo a tabela inteira.
- Correção: fast path **inline** no `guest.h` para a RAM (uma comparação, o caso dominante) e função out-of-line só para o resto. O tamanho mede o efeito (precisa de nova execução).

### Próximo passo
Rodar o probe de novo no console e comparar os tempos (P19).

## 2026-12-15 · Sessão 42 — Custo do G() com fast path inline

### Resultado (2^20 leituras, console)
| Caminho | antes | depois |
|---|---|---|
| `G()` na RAM | 23,6 ms (~22,5 ns) | **7,4 ms (~7,0 ns)** |
| leitura direta | 2,2 ms (~2,1 ns) | 2,0 ms (~1,9 ns) |
| `G()` na última janela | 46,1 ms (~43,9 ns) | 48,5 ms (~46,2 ns) |

- O fast path inline trouxe a RAM de ~22,5 ns para ~7,0 ns por acesso (3,2×), ainda ~3,7× a leitura direta.
- A janela fora da RAM continua ~46 ns: é a chamada out-of-line + varredura da tabela. Só importa se o jogo acessar muito essas regiões.

### Conclusão
- A tradução checada é viável: 14/14 PASS no console e custo medido. O aceite final depende de quantos acessos o jogo faz por frame, que só se mede com o port rodando (P19 fechada como medida; otimização futura se precisar).

## 2026-12-15 · Sessão 43 — O port do OpenRAC compila no PC (referência)

### O que foi feito
- Importados do clone pinado o restante da árvore que o build do port usa: `games/` (catálogo e tabelas), `sdk/` (headers do mod SDK) e `tools/` (hostgen e utilitários de build).
- Marcador `STANDALONE` na raiz (o `tools/openrac_common/paths.py` o aceita como raiz de tooling).
- `games/rac1/decomp` e `games/rac1/ntsc-decomp` por symlink local ao clone pinado da decomp (ignorados pelo git).
- Patch local de paridade (`tools/port-build/patches/0001-skip-parity-with-one-decomp.patch`), aplicado só durante o build e revertido depois: o check exige as quatro versões do decomp.

### Resultado
- `openrac-rac1-pal` **compilou e linkou** no PC: `[1712/1712] Linking CXX executable openrac-rac1-pal` (47 MB), com SDL3, glslang/SPIRV-Tools, renderer e a plataforma do port.
- `port/` ficou limpo depois (o patch de paridade foi revertido).

### Próximo passo
Configurar a mesma árvore com o toolchain do xsdk (`powerpc-xsdk-elf`) para o 360 e ver o que falta: o port é 64-bit e usa SDL3/OpenGL, que o 360 não tem.

## 2026-12-15 · Sessão 44 — Build 360 do port: configure ok, primeiras lacunas de host

### O que foi feito
- `tools/port-build/patches/0002-allow-32bit-build.patch`: `OPENRAC_32BIT` permite o build de 32 bits (o `CMakeLists.txt` recusava).
- Configure do port para `powerpc-xsdk-elf` com o toolchain do xsdk: **ok** (`OPENRAC_PORT_WINDOW=OFF`, `OPENRAC_ENHANCED_RENDERING=OFF`, `OPENRAC_32BIT=ON`).
- Build de `openrac-rac1-pal` para PPC: o `hostgen` roda e a biblioteca do port começa a compilar.
- Shims de `dlfcn.h`/`execinfo.h` (`tools/port-build/shim/`, stubs inline, só no include path do build 360): o console não tem carregamento dinâmico nem backtrace.

### Resultado
- `common/crash.cpp` compila com os shims.
- Próximas lacunas de host: `rusage.ru_maxrss` (`common/process.cpp`) e `CLOCK_THREAD_CPUTIME_ID` (`common/slow_cpu.cpp`), que o newlib do 360 não tem.

### Próximo passo
Fechar as lacunas de host uma a uma (shim ou patch de fonte) até o programa do jogo linkar para o 360.

## 2026-12-16 · Sessão 45 — O programa do jogo linka no 360 (P20)

### Objetivo
Retomar do handoff da sessão 44 e fechar as lacunas de host até `openrac-rac1-pal` linkar para o PowerPC do 360.

### O que foi feito
- Lacunas de host fechadas no port (comentário no código, guarda `__XSDK__` ou shim):
  `rusage.ru_maxrss` (`common/process.cpp`), `CLOCK_THREAD_CPUTIME_ID`
  (`common/slow_cpu.cpp`), `sys/sysinfo.h`/`sys/utsname.h` (`common/system_info.cpp`),
  `sys/ucontext.h`, `sigaction`/`SA_SIGINFO`/`si_addr` (`runtime/crash.cpp`),
  `shm_open`/`MAP_NORESERVE` (`runtime/memory.cpp`), `sys/vfs.h`
  (`game/common/mod_library.cpp`), `SA_ONSTACK` (`game/common/program/tools.cpp`),
  `sigaltstack` (`common/crash.cpp`), `pthread_kill`/`sigaction` no watcher,
  `clock()` sobre o relógio monotônico (`runtime/host_env.cpp`).
- `__int128` no código gerado: `openrac_ti`/`openrac_uti` declarados no
  `openrac/guest.h` (ADR-010); o hostgen escreve o tipo pelo nome do port
  (`lower.py`, `program.py`), não emite os typedefs por unidade e corta 128 bits
  para inteiro da máquina com `openrac_low_u32/u64`.
- Conflito da libc do jogo com a newlib do 360: `prep.py` renomeia os internos
  (`_reent`, `_Bigint`, `__Long`, `__ULong`, `__sbuf`) para `game_*` no texto do jogo.
- Shims novos em `tools/port-build/shim/`: `endian.h` (Luau big-endian) e
  `RTLD_LOCAL` no `dlfcn.h`.
- Mudanças do port consolidadas em `tools/port-build/patches/0003-xsdk-host-gaps.patch`.

### Resultado
- **360:** `openrac-rac1-pal` linkou: ELF32 PowerPC big-endian, 30,7 MB
  (`/tmp/opencode/port-build-360b`).
- **PC:** o build de referência continua linkando (677 arestas, x86-64).
- **XEX:** `out/work/xsdk/tools/elf2xex.py` empacotou o ELF em XEX2
  (`out/work/xex/openrac-rac1-pal.xex`, 15,5 MB) e a pasta de teste
  `out/work/xex/openrac-boot/` está pronta para o console.
- Testes do hostgen: 291 + 32 OK.

### Descobertas
- O PPC 32-bit não tem `__int128` nem `_BitInt(128)` em GCC/Clang (pesquisa externa de 2026-12-15): a emulação é nossa.
- O conflito `_reent`/`_Bigint` é o de portar uma libc de jogo sobre outra newlib; a solução é isolar os nomes, não fundir as structs.
- Precedentes de port para 360 trocam os dados na fronteira (Halo 3 ODST, L4D2) ou fazem o jogo inteiro rodar num "mundo little-endian" por IR (Daytona); o segundo exige controle do compilador que não temos.

### Decisões
- ADR-010: representação provisória do inteiro de 128 bits no 360.

### Pendências
- P13 (M8.2): os leitores de assets ainda leem multibyte cru no big-endian.
- P21: aritmética/ABI de 128 bits além de cópia e zero.
- P09/P12: empacotar o ELF em XEX e montar a pasta de jogo.

## 2026-12-16 · Sessão 46 — Primeiro boot no console e runtime de 32 bits integrado

### Objetivo
Rodar o port no console, ler o log e destravar o primeiro bloqueio real.

### O que foi feito
- Pasta de jogo montada no formato de jogo extraído do 360 (default.xex na raiz,
  arquivos do jogo ao lado, sem ISO) em `out/work/game-packages/OpenRAC - Ratchet & Clank (PAL)/`,
  com os arquivos do disco extraídos por `tools/extractor.py`.
- Primeiro boot no console: o port achou os dados e inicializou (sessão, jogo,
  sistema, CPU), parando em `could not reserve 4 GB of address space for game memory`.
- Integração do modelo de janelas do P19 ao runtime de verdade: `tools/port-build/src/guest_windows.c`,
  `G()`/`GADDR()` com janelas no `guest.h` (`OPENRAC_32BIT`), `memory.cpp` mapeando as
  regiões em janelas e traduzindo todos os acessos, `OPENRAC_32BIT` como definição
  de compilação, e os usos diretos de `openrac_guest_base + endereço` (vsync,
  game_host, mod_scripts) trocados por `G()`.
- `default.xex` reempacotado (25 MB).

### Resultado
- Build 360 com o runtime de 32 bits: `[706/706] Linking CXX executable openrac-rac1-pal`.
- Build PC: linka; testes do runtime no PC 5/5 (`runtime`, `expanded_memory`,
  `guest_split`, `ee_ops`, `memory_elf`).
- Caminho de 32 bits no host (`/tmp/opencode/port-build-32`, x86-64 com `OPENRAC_32BIT=ON`):
  `runtime`, `expanded_memory` e `ee_ops` passam; `guest_split` e `memory_elf` ainda
  falham (o segundo testa falhas do modelo plano de 64 bits) - P24.

### Descobertas
- O novo default de pasta de dados no 360 funcionou: o programa encontra `iso_data/rac1`
  ao lado do `.xex` (o log do primeiro boot ainda era do XEX antigo, com `setenv`).
- O log do console fica em `default.log` ao lado do `.xex` (o xsdk nomeia pelo executável).

### Pendências
- P22: novo teste no console com o XEX de 32 bits.
- P23: backend de plataforma do 360 (ADR-009).

## 2026-12-16 · Sessão 47 — Boot no console com o runtime de 32 bits: o bloqueio é endianness

### Objetivo
Rodar no console o XEX com o runtime de 32 bits (janelas) e ler o log.

### Resultado
- O port **passou da reserva de memória** e inicializou as janelas: carregou o executável
  (`SCES_509.16: 1 segments loaded, entry 0x12d868`), abriu o display headless e leu o
  modo de vídeo.
- Depois entrou num laço de leitura de disco com parâmetros impossíveis:
  `disc read of 2717908992 sectors at 490209280 failed` (14.373 vezes).
- Tela preta é esperada: display headless (sem backend de janela, P23) e o jogo parado
  no laço de leitura.

### Diagnóstico
- Os parâmetros estão **trocados de byte**: `2717908992 = 0xA2000000` → `162` setores e
  `490209280 = 0x1D380000` → setor `14365`. O jogo pede 162 setores no setor 14365,
  mas o código traduzido roda no PowerPC big-endian e lê dados little-endian do disco/
  executável com loads nativos.
- É o bloqueio do M8.2 (P13): conversão de endianness por formato, entre a memória do
  jogo (LE) e o host (BE). Sem ela o jogo lê tabelas e estruturas trocadas.

### Próximo passo
- M8.2: inventário de acessos feito em `docs/10-arquitetura/ENDIANNESS-M8.md` (81.425
  `GREF`, 98.806 campos via `G`, 2.009 tipos, mistura de larguras) e recomendação do
  modelo A (memória LE + swap por acesso, emitido pelo hostgen). Falta o ADR com a
  decisão e o protótipo na trilha de boot (P25); depois retomar o backend (P23).

## 2026-12-16 · Sessão 48 — Acessos endian-aware no hostgen (núcleo do modelo A)

### O que foi feito
- Helpers de load/store por largura no `openrac/guest.h` (`openrac_ld/st_u16/s16/u32/s32/u64/s64/f32/f64`):
  invertem os bytes no host big-endian e são no-op no little-endian (PC).
- O `hostgen` (`lower.py`) emite os helpers em leitura escalar, atribuição, composta
  e `++`/`--`, sempre através de `G()`; cópias de struct e de quadword seguem como bytes.
- Correções vindas dos testes: o helper recebia o endereço do guest como ponteiro do host;
  o store precisava devolver o valor (atribuições encadeadas); o read-modify-write
  reavaliava a expressão.

### Resultado
- Hostgen: 323 testes OK.
- Build 360: linka (`[527/527]`); XEX reempacotado (25,9 MB) na pasta de jogo.
- Build PC: linka; testes do runtime 5/5.

### Pendência
- O C escrito à mão ainda usa `GREF` nativo (1.388 no rac1): P25.
- Teste no console com este XEX.

## 2026-12-16 · Sessão 49 — Modelo A no C à mão e nos assets

### O que foi feito
- Reescritos 1.254 dos 1.388 `GREF` do C escrito à mão (rac1+common+runtime) para
  `openrac_ld_*`/`openrac_st_*`, com um rewriter que distingue leitura, atribuição,
  composta e `++`/`--` (script em `out/work/endian_rewrite.py`).
- Casos especiais à mão: `&GREF` (camera, collision_check), macros lvalue
  (`U32/S32/F32/...` em collision e moby_grid, `CARD_WORD` em play, `SCREEN_LEFT/TOP`
  em hud) e referências C++ (`options_menu`, `mod_ui`).
- `port/assets/bytes.h`: `from_le`/`to_le` nos leitores/escritores escalares.
- `default.xex` reempacotado.

### Resultado
- Build 360 linka; build PC linka; testes do runtime no PC 5/5.

### Pendência
- Records lidos em bloco e os poucos pontos de C host com `openrac_guest_base`
  direto: listados em `docs/10-arquitetura/ENDIANNESS-M8.md` (P13/P25).
- Teste no console com este XEX (P22).

## 2026-12-16 · Sessão 50 — O jogo roda no console sem crash (main loop)

### O que foi feito
- Corrigido o flush de som (`func_0012DDC0`, hand.c) que lia a fila com `memcpy` cru: 6 pontos agora usam os helpers LE (palavras, ponteiros, callbacks, header u16).
- Corrigida a atribuição composta de ponteiro no gerado (`ResetGsRegisters`, `GREF(gaddr, ...) += n`), que escapava dos helpers.
- Handler de exceção do kernel no 360 (`RtlSetVectoredExceptionHandler`, ordinal 0x36D) instalado no crash handler do port: registra código, endereço, IAR e LR no log.

### Resultado
- Console: o port **não crasha mais**; roda a main do jogo, lê o disco e entra no loop (log de 3.076 linhas, sem fault).
- Mostra os modos de vídeo (512x512 → 512x448) e avisa `sound: no bank at sector 14527`.
- `mkdir` do memory card falha (`0xC0000035`) em `game:\.local\share\openrac\memcard\SCES_509.16`.

### Pendências
- P23: backend de plataforma (display/entrada/áudio) — o jogo roda headless, sem desenhar.
- P22: investigar o loop de `video mode` e o caminho do memory card no console.
- P25: os 166 `memcpy` guest<->host do C à mão.

## 2026-12-16 · Sessão 51 — M8.2: C à mão em oito lotes

### O que foi feito
- 166 `memcpy` entre memória do guest e host triados por arquivo, em oito lotes:
  kernel.c, guest.cpp, world/hero_grab, render_native/vector/strips,
  collision_check/collision/hand/play, graph/vu0/pad/mc/frame/moby_snapshot,
  menus/vsync/game_host, partículas/efeito/frame_list_owner.
- 76 convertidos para os helpers tipados (words, floats, matrizes, structs campo
  a campo); 90 mantidos por serem cópias de bytes/quadwords/opacos.
- Helpers de float (`openrac_ld_floats`/`openrac_st_floats`) no guest.h.

### Resultado
- Build 360 e PC linkam em todos os lotes; testes do runtime no PC 5/5.
- `default.xex` reempacotado com a rodada inteira.

### Pendência
- Teste no console (P22); 3 pontos de `openrac_guest_base` direto e P24 seguem.

## 2026-12-16 · Sessão 52 — Boot sem crash e laço do memory card

### Resultado
- Console: o jogo roda sem fault com os oito lotes do M8.2; nenhum `video mode` repetido.
- O log repete 413 vezes `mkdir: NtCreateFile(game:\.local\share\openrac\memcard\SCES_509.16)
  failed: 0xC0000035` (colisão de nome: o caminho já existe). É o `mkdir` do xsdk, não do port;
  o jogo consulta o card a cada frame.
- Tela preta esperada: display headless (P23).

### Próximo
- Backend de plataforma do 360 (P23).

## 2026-12-16 · Sessão 53 — Backend 360: input do console no jogo

### O que foi feito
- `openrac_game_pad` ganhou o caminho `__XSDK__`: lê `rac::platform::read_pad` (XAM no
  `platform/src/xbox360/input.cpp`) e monta o relatório DualShock do jogo (botões
  ativos em baixo, sticks 0x80 no repouso, eixo y invertido em relação ao XInput).
- `input.cpp` do `platform/` passa a compilar no `openrac_runtime` quando o alvo é o
  xsdk (`if(XSDK)` no CMake do port), com `platform/include` no include path.

### Resultado
- Build 360 linka; `default.xex` reempacotado.

### Pendência
- P23 segue: display (vídeo), áudio e relógio do backend; o renderer é M10.

## 2026-12-16 · Sessão 54 — Backend 360: display

### O que foi feito
- `vsync.cpp`: no 360, o primeiro blank abre o `rac::platform::Display` e cada tick limpa um frame
  e o apresenta (não bloqueante, `begin(0)`, para o pacing continuar sendo o do port).
- `video.cpp` e `time.cpp` do `platform/src/xbox360` entram no runtime quando o alvo é o xsdk.

### Resultado
- Build 360 linka; `default.xex` reempacotado. A tela deve sair do preto para uma cor que muda
  lentamente, provando o caminho de vídeo.

## 2026-12-16 · Sessão 55 — Backend 360: áudio

### O que foi feito
- `tools/port-build/src/xsdk_audio.cpp`: thread de mixagem do port (`openrac_sound_render`, 512 frames)
  enfileirando no `rac::platform::AudioOutput` do console (48 kHz estéreo s16), iniciada no play().
- `audio.cpp` e `time.cpp` do `platform/src/xbox360` no runtime; o header do mixer vem da camada do jogo
  por propriedade de arquivo-fonte no CMake.

### Resultado
- Build 360 linka; `default.xex` reempacotado.

### Pendência
- P23: falta o adaptador completo da janela do frontend (g_window), que depende do renderer (M10).

## 2026-12-16 · Sessão 56 — Leitura dos lumps de 4 GB no 360

### O que foi feito
- Boot com display OK (1280x720 escalado para 1080p, contador de linha chegando a 720) e sem crash.
- O log mostrou `cannot read 0x2434 bytes at 0xe617a000 of .../0001098.bin`: newlib do 360 tem
  `off_t` de 32 bits, então `std::ifstream` não busca além de 2 GB nos lumps de ~4 GB.
- `tools/port-build/src/xsdk_file.c`: leitura por `NtCreateFile`/`NtReadFile` com offset de 64 bits;
  `sector_map.cpp` usa esses calls no 360 (`Open` guarda o handle do kernel).

### Resultado
- Build 360 linka; `default.xex` reempacotado.

### Pendência
- Testar no console (P22): a mensagem dos level programs deve sumir.

## 2026-12-16 · Sessão 57 — Caminho do kernel normalizado

### O que foi feito
- O boot anterior ficou em tela preta porque `kernel_path` (xsdk_file.c) deixava o componente "."
  do caminho POSIX (`./iso_data/...` → `game:\.\iso_data\...`), e o kernel não o aceita: todas as
  leituras de disco falhavam (`cannot open ./iso_data/rac1/SYSTEM.CNF`).
- `kernel_path` agora tira "." e resolve "..", testado no host para os caminhos reais.

### Resultado
- Build 360 linka; `default.xex` reempacotado.
- 2ª causa da tela preta: `NtCreateFile` com `root_directory = 0` não resolve `game:`; o kernel procura os drives em `OB_DOS_DEVICES` (0xFFFFFFFD), como o `path.c` do xsdk. Corrigido em `xsdk_file.c`.

## 2026-12-16 · Sessão 58 — Memory card sem ruído

### O que foi feito
- `mc.c`: o `mkdir` da pasta do primeiro card só roda quando ela falta (o xsdk loga a colisão a cada consulta do jogo).

### Resultado
- Boot no console: imagem no display, 0 erros de leitura de disco, level program carregado, sem crash.
- Build 360 e PC linkam; `default.xex` reempacotado.

## 2026-12-16 · Sessão 59 — LevelDataHeader com conversor

### O que foi feito
- O erro `hud bank: 0x78740200 bytes at 0x363900 run past the end of a 0xcd4800-byte buffer` era o
  `LevelDataHeader` lido em bloco sem conversor (os campos saem trocados: 0x78740200 → 0x27478).
- `byte_swap` de `ByteRange` e de `LevelDataHeader` em `assets/disc/level.h`.
- Varredura dos 55 tipos lidos em bloco na camada de assets: 34 sem `byte_swap` (muitos são só bytes,
  como `OcclusionMask`; os de campo escalar precisam ser feitos um a um).

### Resultado
- Build 360 e PC linkam; `default.xex` reempacotado.

## 2026-12-16 · Sessão 60 — Header do banco de som em little-endian

### O que foi feito
- `bank_size` e `word` (sound_engine.cpp) leem os campos do header do banco (989snd) com `openrac_ld_u32` em vez de `memcpy` cru: no PPC big-endian o count e a tabela saíam trocados e o banco era recusado (`sound: no bank at sector 14527`).

### Resultado
- Build 360 e PC linkam; `default.xex` reempacotado.

### Pendência
- O parser do banco têm mais campos LE lidos nativamente; o próximo log dirá se o banco carrega ou onde a leitura para.

## 2026-12-16 · Sessão 61 — Campos do grain do banco de som

### O que foi feito
- `grain_field` (sound_bank.cpp) aplica `from_le` nos campos do tone/lfo/child: no PPC o `sample_offset` saía trocado (`0x180100` em vez de `0x11801`) e a amostra era recusada.

### Resultado
- Build 360 e PC linkam; `default.xex` reempacotado.

## 2026-12-16 · Sessão 62 — Renderer 360, fatia 1: triângulo na Xenos

### O que foi feito
- `tools/port-build/src/xenos_probe.c` (+ `xenos_probe_shaders.h`, microcódigo do xsdk MIT):
  um triângulo desenhado pela GPU do 360 a partir do nosso código - carrega os shaders,
  aplica o layout de vértices, aloca vértices e front buffers, desenha, resolve e mostra
  no display por 600 frames.
- Alvo CMake `openrac_xenos_probe` (só no build xsdk) e XEX em
  `out/work/game-packages/Xenos Probe/default.xex`.

### Resultado
- Compila e linka para `powerpc-xsdk-elf` (1,7 MB ELF; XEX de 414 KB).

### Pendência
- Rodar no console: é a prova do caminho GPU (shader, draw, resolve, display) que o
  backend C do renderer vai usar.

### Resultado no console (fatia 1)
- `Xenos Probe/default.xex` rodou no console e desenhou o triângulo colorido sobre
  fundo cinza perfeitamente: o caminho GPU (shader, draw, resolve, display) está provado.

## 2026-12-16 · Sessão 63 — Pipeline de shaders 360 medido

### O que foi feito
- `glslang` 16.3.0 compilado do fonte do port; `libxsc.so` do host localizado.
- Testado o pipeline GLSL → SPIR-V → Xenos nos 18 `.vert`/`.frag` do renderer, com `-G
  --auto-map-locations` (o `xsc` aceita SPIR-V de OpenGL).

### Resultado
- 13/18 passam no glslang; 5 chegam a microcódigo Xenos pelo xsc. As 13 falhas
  restantes são por shader (erros do glslang ou `xsc: refused/malformed`).
- O header Xenos gerado tem o mesmo magic da sonda do triângulo.
- Com os aliases `mp_*` injetados (fp32): 14/18 no glslang e ainda 5 no xsc; o resto é `xsc: refused/malformed` ou falta de define nos shaders de mundo.

## 2026-12-16 · Sessão 64 — Montagem offline dos shaders de mundo

### O que foi feito
- Replicada offline a montagem do renderer: `compose` (primeira linha do estágio + trechos + `#line 2` + resto) e a injeção dos aliases `mp_*`.
- Flags necessárias: `-G --auto-map-locations --auto-map-bindings`.

### Resultado
- `tfrag`/`tie` (vert e frag) passam no glslang e o `xsc` recusa os 4.
- Próximo: bisseccionar o que o xsc recusa.

## 2026-12-16 · Sessão 65 — Bisseção do direct.frag: int uniform

### O que foi feito
- Bissecção do `direct.frag`: com main mínima compila; trechos comuns do mundo compilam.
- Sondas mínimas: `texture()` simples OK; `if` sobre varying OK; uniform `float` OK;
  leitura de uniform `int` (conversão ou comparação) **recusada**.

### Pendência
- Descobrir a forma aceita de int uniform no xsc (doc menciona b#/i#).

## 2026-12-16 · Sessão 66 — Minimização do direct.frag: helper com if é a recusa

### O que foi feito
- Minimização automática do `direct.frag` mantendo "glslang compila e xsc recusa".
- O caso mínimo: helper `sample_scaled_picture` com `if` e retorno antecipado.
- Sondas confirmando: helper com `if`/return recusado; helper simples OK; helper com `dFdx`/`dFdy` OK.

### Consequência
- Regra para portar os shaders: sem controle de fluxo em helpers (ternário ou branch na main).

## 2026-12-16 · Sessão 67 — sample_scaled_picture sem branch

### O que foi feito
- `direct.frag`: `sample_scaled_picture` reescrita sem `if`/retorno antecipado (a regra do xsc): os dois resultados são calculados e um ternário escolhe; `max(weight, 1e-6)` evita a divisão por zero.
- Nova minimização: o caso mínimo agora falha com `malformed` (não `refused`), então o invariante da minimização precisa distinguir os status - a recusa restante do shader completo ainda não está isolada.

### Pendência
- Refazer a minimização exigindo exatamente `refused`.

## 2026-12-16 · Sessão 68 — Rumo 2b: shader de replay próprio

### O que foi feito
- Abordagem anterior (portar os shaders do port pelo xsc) posta de lado; `direct.frag` do port restaurado ao original.
- Escrito o nosso par de shaders de replay (`tools/port-build/src/shaders/direct360.vert/.frag`): interface do `direct.vert`, int uniforms como float, sem controle de fluxo em helpers, funções do chip em unidades do GS.

### Resultado
- Os dois compilam para microcódigo Xenos (100 e 500 words).
- A sonda do console (`openrac_xenos_probe`) passou a usar o nosso par de shaders (`direct360_shaders.h`, gerado do GLSL) com o layout de vértices do `direct360.vert` (posição, stq, cor, fog): o próximo passo é validá-la no console.

## 2026-12-16 · Sessão 69 — Replay em software: rasterizador inicial

### O que foi feito
- `tools/port-build/src/gl360/soft_raster.{h,cpp}`: frame 0xAARRGGBB, clear, z-buffer e triângulos com
  cor interpolada (barycentric) e depth test, com recorte no alvo.
- Teste `test_soft_raster.cpp` (compilado com g++ no host): fill, cor, fora do triângulo, depth
  test nos dois sentidos - **PASS**.

### Comando
`cd tools/port-build/src/gl360 && g++ -std=c++20 -O2 soft_raster.cpp test_soft_raster.cpp -o /tmp/test && /tmp/test`

### Próximo
- Texturas (PSMCT32 primeiro), alpha test, blend e a ponte com o interpretador GS do port.
- Estendido: textura (modulate, unidade 0x80), alpha test e blend por alpha de origem; testes novos no PC (textura, alpha test rejeitando, blend misturando) - PASS.
- Interpolação com correção de perspectiva (w por vértice), com teste comparando ao caso plano: PASS.

## 2026-12-16 · Sessão 70 — P13: hero attachments sem base plana

### O que foi feito
- `hero_attachments.c`: com `ram == NULL` (as janelas do 360, sem base plana), os acessos vão por `G()` com os helpers LE; o caminho de testes com buffer continua igual.
- `front_end.c` já passava `openrac_guest_base` (NULL no 360), então o shadow map deixa de receber 0 à força.

### Resultado
- Build 360 e PC linkam; teste do runtime no PC passa; `default.xex` reempacotado.

### Pendência
- P13: restam `mods.cpp` (API de mods) e `asm_part.h` (partes no Android), ambos não-boot, e a validação visual de um nível (renderer).
- Textura do chip no replay: `ps2_texture.{h,cpp}` lê o pixel pelo `swizzle::nibble_address` do próprio port (sem reimplementar o layout), com teste no PC (round-trip de cada texel e unicidade de endereço) - PASS.
  Comando: `g++ -std=c++20 -I port -I port/runtime/include -I port/game/common/include -I tools/port-build/src/gl360 tools/port-build/src/gl360/ps2_texture.cpp port/renderer/textures/texture.cpp tools/port-build/src/gl360/test_ps2_texture.cpp -o /tmp/test && /tmp/test`
- `ps2_texture`: `decode` converte a textura do chip inteira para linhas ARGB (o rasterizador amostra linear), com teste comparando cada pixel ao `texel32` - PASS.
- `direct.cpp` compila isolado no host (`-fsyntax-only` com `-I port -I port/runtime/include -I port/game/common/include -I sdk/include -I generated`) e o objeto pede exatamente 48 funções de `openrac::gl` (nenhuma de shader) - inventário no RENDERER-360.md.

## 2026-12-17 · Sessão 71 — Replay em software: o `openrac::gl` e o renderer no build 360

### O que foi feito
- `tools/port-build/src/gl360/soft_gl.{h,cpp}`: o backend `openrac::gl` em software sobre o
  rasterizador. Modelo de objetos (texturas 0xAARRGGBB, buffers, VAOs por location, FBOs,
  renderbuffers de cor/profundidade, objetos de shader/programa), estado fixo (viewport, scissor,
  depth, blend com fatores/equação, máscaras de cor, clear) e `glDrawArrays`/`glDrawElements`
  executando o par `direct.vert`/`direct.frag`: atributos 0 posição, 1 stq, 2 cor, 3 fog; Q dividido
  por pixel; textura com filtro/wrap; `tfx`, `tcc`, fog, alpha test com os comparadores do GLSL e
  `source_scale`. `load()` ignora o loader e devolve true. A tabela inteira do `gl.h` está
  preenchida (as raras entram como stubs).
- `soft_raster.{h,cpp}` estendido com o estado que o replay usa: blend do GL (fatores, equação,
  cor constante), função/máscara de profundidade, máscara de cor, alpha test por comparador, fog,
  filtro linear e wrap de textura, divisão S/Q e os caminhos de distância de fonte e
  `source_scale`. Os campos novos têm defaults que preservam o primeiro passe; o teste antigo
  continua PASS.
- `soft_shader.cpp`: a classe `Shader` do port (build/use/uniform/release) sobre os programas do
  GL em software; o programa é reconhecido pelo texto GLSL (o par direto e a variante mascarada).
  Nada de `program_cache`, `shader_variants` ou `gl_warmup` no 360.
- `soft_present.{h,cpp}` e `soft_support.cpp`: o feed do replay (cadeia DMA → stream VIF → só os
  DIRECT → `DirectRenderer::submit`), o presente na frente do display no layout tiled da Xenos
  (a fórmula do `xsdk_tiled_2d`) e as definições mínimas que o renderer pedia (`readable`,
  `record_colour`, `FrameView::valid`, efeitos de tela).
- `port/CMakeLists.txt` (patch 0003): alvo `openrac_renderer_360` no build xsdk com
  `renderer/direct`, o pool de texturas e dependências, os nossos `soft_*`, o texto dos shaders
  diretos embutido; `port/cmake/Games.cmake` liga o alvo ao jogo com `OPENRAC_XSDK_RENDER=1`, e
  `program/game_host.cpp`/`program/vsync.cpp` alimentam e apresentam o replay nesse modo.
- `tools/port-build/shim/xxhash.h`: FNV-1a no lugar do xxHash no 360 (o caminho de packs PCSX2,
  que o pacote do console não tem), já que a dependência não é baixada nesse build.

### Resultado
- `soft_gl` compila isolado com o comando do RENDERER-360.md; `test_soft_gl` (programa direto,
  VAO, textura, FBO, cópia e blend) - **PASS**.
- `test_direct_soft` no PC, com o `DirectRenderer` e o `GifInterpreter` reais sobre o GL em
  software, o pool de texturas real: sprite vermelho e sprite texturizado - **PASS**.
- Build 360 (`openrac-rac1-pal`) linka com o renderer dentro; o build PC segue igual e os 5
  testes pedidos (`runtime`, `expanded_memory`, `guest_split`, `ee_ops`, `memory_elf`) passam.

### Pendência
- Rodar o XEX novo no console e ler o `default.log` (o título deve desenhar em vez da cor de
  clear). O `rac1_hud_panels_test` do build PC falha por símbolos do próprio teste (`G`,
  `openrac_ld_s32`), sem relação com esta sessão.

## 2026-12-17 · Sessão 72 — Replay no console: do verde ao menu interativo

### O que foi feito
- Primeira execução do replay no console (log em `out/work/console-logs/`): tela preta com o
  texto legal desenhado e depois um quadrado verde de tela cheia.
- **Bug do filtro VIF**: o UNPACK era dimensionado pelo imediato do código (o endereço de destino
  na VU1) em vez do campo NUM (bits 16–23). O stream desalinhava e o interpretador GS recebia
  lixo (`VIF command 0x09`). Descoberto capturando um dump VIF real no PC
  (`OPENRAC_DUMP_VIF`, jogo sob Xvfb + llvmpipe) e rodando-o pelo mesmo caminho do replay; o
  filtro virou `soft_vif.cpp`, testável no PC. Com o dump de 2,9 MB o stream agora é consumido
  por inteiro.
- **Endianness do leitor**: no PPC big-endian o `read32`/`read64` do `direct.cpp` copiava os
  words little-endian do guest sem trocar (`0x50000009` lido como `0x09000050`). Corrigido com
  `std::endian` (no-op no PC).
- **Draw buffer**: o display de 448 linhas desenha no bloco 0xE00 (416 linhas), mas o replay
  ficava no default 0x1000: todo o 2D ia para um alvo off-screen e a tela só recebia o clear
  verde. `openrac_game_set_display` agora informa bloco/linhas ao replay, como o frontend.
- **Pictures nativas**: `openrac_frame_picture_image` (boot pictures, fundos de menu) só o
  frontend da janela desenhava. O replay agora decodifica a imagem (4/8/32 bits, paleta na
  ordem guardada) da memória do jogo e a põe no frame com o retângulo, a modulação e o blend.
- **Medição**: o log a cada 120 frames traz os microssegundos de desenho e de escala para o
  display, mais o frame em mapa de cor e os 16 primeiros draws com cor e caixa.
- **Desempenho (medido no console)**: 382–872 ms de desenho e ~50 ms de escala por frame; o
  rasterizador em software é o gargalo (pixels de tela cheia com textura e blend). Otimizações
  feitas: bordas incrementais por pixel, uma leitura do estado por triângulo, sem divisão de
  perspectiva quando os w são 1 e sem divisão de Q quando os q são 1; o `%` da amostragem de
  textura só roda quando a coordenada sai da textura e o blend usual (As, 1-As, ADD) tem caminho
  direto; na escala, o mapeamento de colunas e linhas de destino é pré-computado. A escala caiu
  de ~50 ms para ~13 ms; o desenho continua o alvo.
- **Novas medições (PC, i3 2,2 GHz)**: fill de tela cheia com blend padrão 15,4 ms no caminho
  geral e 3,5 ms no caminho rápido de cor constante (inteiro, sem clamp float por canal); fill
  texturizado 26 ms (nearest) e 52 ms (linear) - o caminho texturizado é o que domina o console.
  Interpolar só o que o shader lê (stq/fog) rendeu pouco; o custo está no laço por pixel.
- **Log das pictures**: as primeiras 8 pictures dizem tamanho, bits, swizzle, endereço e
  retângulo (ou por que não desenharam). Uma boot picture de 512x448 32 bits é decodificada da
  memória; ela era desenhada no frame na hora do registro e o clear do GS, executado depois no
  flush, a apagava. As pictures passaram a ficar numa fila e são desenhadas depois do flush, na
  ordem em que o jogo as registrou. Medido: a picture aparece por um frame (6.295 pixels acesos)
  e o jogo não a reenvia; o frame é limpo a cada tick, então ela não persiste. Isso aponta para
  a próxima fidelidade: no console o display buffer (bloco 0) e o draw buffer (0xE00) são
  superfícies separadas que o replay hoje funde numa só.

### Resultado
- No console: texto legal, "Press Start", menu sim/não com ícones dos botões — o jogo está
  interativo pelo replay. Fundos ainda pretos (pictures) e o frame lento (o usuário sente o
  atraso depois do clique).
- No PC: `test_soft_gl` (PASS), `test_direct_soft` (PASS, incluindo a boot picture: transferência
  para o draw buffer vira draw) e o dump VIF real consumido sem erro.
- Build 360 (`openrac-rac1-pal`) linka e o XEX foi reempacotado na pasta de jogo.

### Pendência
- Rodar com as pictures e a medição, ver o log (desenho × escala) e otimizar o frame.
- `rac1_hud_panels_test` do build PC completo falha por símbolos do próprio teste (`G`,
  `openrac_ld_s32`), sem relação com o replay.

## 2026-12-17 · Sessão 73 — Harness no PC do replay e otimizações medidas

### O que foi feito
- **Harness no PC**: opção `OPENRAC_SOFT_REPLAY` no CMake do port; o jogo roda headless
  (sem janela) no PC com o mesmo replay do 360 e escreve o frame em PPM a cada 30 ticks
  (`replay::write_frame`, chamado no fim do tick em `program/vsync.cpp`). É o ciclo local para
  validar cada correção sem o console; as telas conferem com as do console (texto legal,
  "PRESS START").
- **Atribuição do tempo**: no PC, ~99,7% do tempo de desenho é rasterização (`soft::raster_seconds`
  mede o `glDrawArrays`). Fill de tela cheia texturizado: ~24 ms nearest, ~48 ms linear; fill liso
  de cor constante com blend: 3,5 ms (caminho rápido inteiro).
- **Otimizações**:
  - `std::floor` de float no PPC é uma chamada a `floorf`; trocado por conversão inteira
    (`floor_int`) na amostragem e nos floors do shader;
  - interpolação só dos atributos que variam (cor/st/fog iguais nos três cantos não são
    interpolados);
  - o blend inteiro do caminho rápido (já feito) e o caminho rápido para fills constantes;
  - reuso do frame quando a lista decodificada é idêntica à do tick anterior e a imagem escalada
    é copiada quando nada mudou (não dispara no título: a lista muda a cada tick).
- O jogo do harness roda a ~55 fps no PC nas telas leves; no console o PPE in-order é ~10x mais
  lento por pixel que o i3.

### Conclusão
O replay em software no PPE tem teto de desempenho: por melhor que fique o laço, o caminho
fluido do produto final é o renderer na Xenos (sonda e shaders já provados). O replay serve como
referência de correção e para telas de menu. Próximos cortes possíveis: vetorização VMX do laço e
escala de resolução interna.

## 2026-12-17 · Sessão 74 — Harness interativo, correções medidas e testes

### O que foi feito
- **Harness interativo**: pad roteirizado por `OPENRAC_SOFT_PAD` ("primeiro-último:botão,...",
  ticks), lido pelo fallback do pad em `game_host.cpp` no build `OPENRAC_SOFT_REPLAY`. Com ele o
  jogo roda até a tela do memory card dentro do harness (a mesma que o console mostra), sem
  console.
- **Correção real achada pelos testes**: o scissor em `soft_gl.cpp` lia um campo que o
  `glEnable(GL_SCISSOR_TEST)` nunca atualizava - nenhum scissor era aplicado. Agora lê o estado
  do `glEnable`, como depth e blend.
- **Medição de fragmentos**: `soft::raster_fragments` conta os pixels cobertos; no PC o menu do
  card custa ~549 mil fragmentos em ~27 ms (~106 ciclos por fragmento no i3), e a tela de
  título preta custa ~0,2 ms (o 2D quase não desenha lá: é o mundo 3D).
- **Testes novos/estendidos**:
  - `test_soft_vif`: stream sintético com NOP, STCYCL, UNPACK de várias larguras, MPG, MSCAL,
    DIRECT e FLUSH - só os DIRECT e seus payloads saem, na ordem;
  - `test_soft_gl`: scissor, máscara de cor, além de programa, VAO, textura, FBO, cópia e blend;
  - `test_direct_soft`: sprite liso, texturizado e a boot picture (transferência para o draw
    buffer vira draw), e o dump VIF real como entrada opcional.
- **Determinação do limite do 2D**: no harness, depois do "Yes" do card, a tela fica preta para
  sempre (0 a 88 pixels acesos) com o save criado - é a tela de título 3D do jogo, que depende do
  renderer do mundo (M11). O replay 2D fez o que lhe cabe.

### Resultado
- Build 360 linka; XEX reempacotado. Harness no PC reproduz o fluxo do console (legal → press
  start → card → título) e serve de referência para as próximas frentes.

## 2026-12-17 · Sessão 75 — Custo por fragmento: painéis off-screen e resolução interna

### O que foi feito
- **Medição por ablação** no PC: o fragmento texturizado custa ~106 ciclos; a amostragem de
  textura ~5 ms de um fill de tela cheia; a cauda (clamps, conversão de saída, blend) era a maior
  parte - reescrita em bytes/inteiros, o fill texturizado caiu de ~24 ms para ~18,5 ms.
- **Painéis off-screen**: o lado era fixo em 1024 porque `fit_offscreen` só rodava no
  `prepare()`, que o replay não chama. Agora `flush()` ajusta o lado, `g_offscreen_least_scale`
  (direct.h) permite escala 1 no replay, e o painel fica em 512. O menu do card caiu de ~549 mil
  para ~137 mil fragmentos e de ~27 ms para ~10 ms no PC.
- **Resolução interna do replay**: a superfície de desenho agora é 3/4 do chip (384x336; o
  `DirectConfig` segue 512x448). A legibilidade no harness se mantém e é mais 1,8x.
- **Harness reprodutível**: limpar `~/.local/share/openrac/memcard` antes das corridas (o save
  criado numa corrida muda o fluxo da seguinte).

### Resultado
- Menu do card: ~27 ms -> ~10 ms por frame no PC (2,7x), com a mesma aparência.
- Testes: `test_soft_raster`, `test_soft_gl`, `test_soft_vif` - PASS.

## 2026-12-17 · Sessão 76 — M11: caminho do mundo, dados de nível e VMX

### O que foi feito
- **MCPs**: o servidor de filesystem negava `/tmp/opencode/refs` (e o symlink
  `games/rac1/decomp`) porque o OpenCode expõe só a pasta do workspace como root e o servidor
  substitui por ela os diretórios da linha de comando. Um proxy
  (`.opencode/mcp-filesystem-roots.mjs`) responde `roots/list` com as pastas configuradas; os
  três MCPs (memory, filesystem, sequential-thinking) respondem.
- **Log do último XEX** (`default.log` de 2026-12-17 20:25, commit ff3d784): sem fault. A boot
  picture 512x448 32 bits é decodificada e desenhada. Medições do log: frame 241 com 39.552
  fragmentos em 86,5 ms de desenho (+55 ms de escala), frame 481 com 520 fragmentos em 4,9 ms,
  frame 601 com 0 em 2,0 ms; ~55 ms por frame só na escala. O menu do card (esperado ~137 mil
  fragmentos) não foi alcançado nessa corrida, então o número novo não foi confirmado no
  console.
- **M11 - diagnóstico**: todas as fontes do frontend e do mundo compilam no XSDK com
  `-fsyntax-only -DOPENRAC_FRONTEND=1` (frame.cpp, world.cpp, scene_frame.cpp,
  renderer/world/*, renderer/effects/*; os erros restantes são só headers de shader gerados).
  O caminho do mundo pede 43 símbolos de `openrac::gl`: 37 implementados no soft GL, 5 stubs
  (`glBindBufferBase`, `glGetUniformBlockIndex`, `glUniformBlockBinding`, `glTexBuffer`,
  `glFinish`) e nenhum faltando - o que falta são os programas de shader da cena.
- **Arquitetura (ADR-012)**: o jogo desenha o mundo pela trilha da cena (`LevelScene`,
  `port/scene`), não pelos world renderers soltos (`openrac_renderer_world`): o único cliente
  destes é o teste `gl_smoke`. O replay 2D não pode desenhar o 3D (a geometria sai da VU1 pelo
  XGKICK; o stream VIF só tem UNPACK/MPG/MSCAL).
- **Dados de nível**: o pacote não tinha `port/pal/level_NN`; o export foi gerado com o
  extrator do OpenRAC a partir da ISO do usuário - 21 níveis, 807 MB, validados com
  `--check-levels` ("all 21 levels can be drawn").
- **Referência OpenGL**: o build de janela roda sob Xvfb + llvmpipe e desenha o título (nível 99,
  104 modelos): planetas, estrelas, logotipo, construções e o Ratchet. É o frame de referência
  do M11; o replay no mesmo ponto fica preto.
- **VMX**: `soft_vmx.h` é a mesma fonte compilada como Altivec no 360 (`-mcpu=cell`) e como
  emulação elemento a elemento no host. `g_use_vmx` escolhe em runtime (360 ligado, host
  desligado; `OPENRAC_VMX=0/1` força) e o replay grava o checksum do frame.
  - alvo 1: fill de cor constante (4 pixels por vetor, bordas incrementais, depth vetorial,
    blend em bytes com `vmladduhm`);
  - alvo 2: texturizado nearest+clamp (interpolação, modulação, clamp, fog e blend vetorizados;
    gather dos texels escalar).
  - `test_soft_raster` compara os dois caminhos bit a bit (pixels e profundidade) em blend,
    máscara de cor, fog e funções de profundidade - PASS. No harness, `OPENRAC_VMX=0` e `=1`
    deram os mesmos checksums em toda a corrida de 1.100 ticks.
- **Soft GL**: uniformes nomeados (matrizes/arrays), `glTexBuffer`/`glBindBufferBase`/
  `glGetUniformBlockIndex`/`glUniformBlockBinding` implementados, e o primeiro programa do
  mundo: o céu (`sky.vert`/`sky.frag`), com teste no `test_soft_gl` - PASS.
- **Harness do M11 (`OPENRAC_SOFT_GL`)**: o frontend real (janela SDL sob Xvfb) desenha pelo soft
  GL. O nível 99 carrega ("drawing level 99 natively, 104 models"), as 6 camadas do mundo são
  desenhadas a cada frame, o céu entra em lote (5 draws) e o 2D do frontend aparece no dump
  (`OPENRAC_SOFT_GL_DUMP` grava o quadro da janela em PPM). Dos 25 shaders da cena, só o céu tem
  implementação; os outros são pulados com aviso (`OPENRAC_SOFT_GL_LAZY=1`) e o fundo 3D ainda
  não compõe - é a lista do P26.

### Resultado
- `test_soft_raster`, `test_soft_gl`, `test_soft_vif`: PASS no PC; o build 360 compila o
  caminho Altivec do rasterizador.
- O replay 2D segue com os mesmos checksums de antes.
- O gap do M11 está documentado: falta implementar os shaders da cena no soft GL.

### Pendência
- Implementar os shaders da cena no soft GL (P26), um a um, comparando o PPM do harness
  `OPENRAC_SOFT_GL` com o frame do build OpenGL.
- Medir o ganho do VMX no console (o host emulado não mede Altivec).

### Correção após o teste no console
O XEX desta sessão voltou a mostrar o clear azul que muda a cada frame (o loop
azul→rosa): o `Games.cmake` passou a definir `OPENRAC_SOFT_REPLAY=1` só com a
opção de CMake, mas o build do 360 não a passa - e o console sempre desenhou
pelo replay. O log parou no `display: 512x448` sem nenhuma linha de replay. A
condição voltou a valer para `XSDK` também e o XEX foi reempacotado (26,8 MB,
o tamanho do que funcionava).
O rasterizador vetorial também ganhou folga de um vetor nas imagens em que
desenha: as cargas não alinhadas do Altivec leem até 31 bytes além do grupo de
quatro, e o frame termina numa fronteira de página. Checksums do harness
inalterados com `OPENRAC_VMX=0` e `=1`.

### Novo teste no console (XEX de d67cf03)
O replay voltou a desenhar, sem fault, com o VMX ligado (`vmx 1`). Os checksums
dos frames 1, 121 e 241 são **idênticos** aos do harness escalar no PC
(`fa32d706003d8325`, `7af75ec3543d8325`, `5e9ed8af603d8325`) - primeira
evidência no Altivec real de que o kernel vetorial dá a mesma saída do escalar.
Os frames seguintes divergem do PC porque o console recebeu entrada do pad.
Tempos: 87 ms no frame 241 (39.552 fragmentos - praticamente o mesmo do log
anterior, 86,5 ms), 129 ms nos frames 361-601 (58.272) e 200 ms no 721
(212.928) - o mais pesado do log; a escala segue ~56 ms por frame. A
comparação de tempo com a linha de base da sessão 72 (382-872 ms) fica TBD
porque a contagem de fragmentos de então não foi registrada; falta rodar uma
vez com `OPENRAC_VMX=0` e o mesmo pad para comparar conteúdo idêntico.

## 2026-12-18 · Sessão 77 — M11: o primeiro mesh da cena no soft GL

### O que foi feito
- **Instrumentação do harness**: `soft_shader.cpp` registra em log (com `OPENRAC_SOFT_GL_DEBUG`)
  cada programa compilado (reconhecido ou não) e o primeiro uso de cada um. Na corrida do título
  do OpenGL em software, só o `direct` e o `sky` tinham implementação; todas as camadas do mundo
  desenhavam com programas pulados.
- **Família mesh static colour** (`solid static colour` e `alpha static colour`, as variantes
  estáticas de `mesh.vert`/`mesh.frag`) implementada no soft GL:
  - `run_mesh_vertex`: matriz de modelo por atributo (locations 4-7), normal do mundo,
    `view_projection`, termo de fog em espaço de tela (`v_fog_w`) e a textura de luz do tie
    (`texelFetch`);
  - no rasterizador: interpolação da normal e do par de fog, `lit`/`glow` flat do vértice
    provocador, o fragmento estático (texel × cor do vértice × material, cutout/splits do alpha,
    sol fixo, fog) e a conversão de saída;
  - `DrawState::Mesh` carrega os controles (`material_colour`, `cutout`, `lighting`,
    `fog_colour`, splits) e `soft_program.h` ganhou `MeshSolid`/`MeshAlpha`; a classificação
    exige os defines da variante estática (o mesh completo, com mais passes, não é desenhado
    pelo caminho simplificado).
- **Teste**: `test_soft_gl` desenha um triângulo com o programa no formato do mesh (matrizes de
  identidade, textura conhecida, cor do vértice 128) e confere o pixel (vermelho 128, opaco).

### Resultado
- `test_soft_raster`, `test_soft_gl` e `test_soft_vif` PASS no PC; build 360 compila.
- O harness do M11 segue desenhando o 2D no quadro final: as camadas do mundo chamam os
  programas, mas a composição do alvo do mundo na janela ainda depende dos shaders restantes
  (P26). O XEX foi reempacotado com o soft GL novo.

### Console, XEX de e3f50fd (log de 2026-12-18 00:30)
Sem fault, VMX ligado. Frames 1/121/241 de novo com os checksums do PC escalar
(`fa32d706003d8325`, `7af75ec3543d8325`, `5e9ed8af603d8325`). O frame 481
desenhou 635.040 fragmentos em 604 ms (o mais pesado já medido) e o 601,
423.360 em 403 ms; a escala fica em ~56 ms. O custo por fragmento no console
(~2,4 µs) segue ~30x o do PC otimizado. O log agora também traz quantos
fragmentos passaram pelos caminhos rápidos do rasterizador (`... fragments,
N fast, ...`), para a próxima corrida dizer onde o console gasta.

### Onde o console gasta (instrumentação de 2026-12-18)
O relatório passou a separar os fragmentos do caminho geral pelo primeiro motivo
que impede o kernel vetorial (`general-path fragments: blend ... persp ...`) e a
mostrar o primeiro blend não-padrão do frame. No PC, no frame 241, os 39.552
fragmentos são todos texturizados com blend **pré-multiplicado**
(`src 0x1 dst 0x303`, GL_ONE/GL_ONE_MINUS_SRC_ALPHA) - o kernel vetorial só cobre
o blend padrão. O fill rápido ganhou o pré-multiplicado (peso 255, alvo por
1 - alpha, mesma conta inteira nos dois caminhos); o texturizado exige o blend
em float do shader, que fica para o próximo corte. O blend padrão continua
bit a bit entre VMX e escalar no `test_soft_raster`.

### Segunda rodada da instrumentação (log de 00:57) e o kernel sem textura
O log confirmou o blend pré-multiplicado no frame 241 (39.552 fragmentos, todos
no motivo `blend`) e mostrou que no frame 361 o grosso (211.680 de 212.928) cai
em `other`: draws **sem textura** no caminho geral. A quebra dos motivos foi
detalhada (`noconst`, `fog`, `w`, `atest`, `sscale`) para o próximo log dizer
qual condição os barra, e o kernel vetorial passou a desenhar também draws sem
textura (fragmento = cor interpolada), com o blend padrão. No PC, depois disso,
o frame 241 aparece barrado pelo **alpha test** (o texto 2D em duas passagens) -
o próximo caso a cobrir se o ganho justificar (triângulos finos de glifo
limitam o ganho do kernel de 4 pixels).

### Lote do kernel vetorial (2026-12-18)
Em vez de uma condição por rodada, o kernel texturizado passou a cobrir de uma
vez, e o `test_soft_raster` compara bit a bit com o escalar em todos:
- **alpha test** (as duas passagens do desenho duplo, com `alpha_keep_failing`);
- **source scale** (formas 1, 2 e 5 do shader);
- **filtro linear** e coordenadas com **wrap repeat** (o gather é o mesmo `sample()`);
- **blend pré-multiplicado** (`ONE, ONE_MINUS_SRC_ALPHA`) com a mesma expressão
  float do caminho escalar (que ganhou um ramo dedicado em bytes);
- desenho **sem textura** com as cores interpoladas (feito na rodada anterior).
A corrida completa do harness com `OPENRAC_VMX=0` e `=1` (800 ticks, pad
roteirizado) deu os 7 checksums idênticos. O motivo restante no log é só
`persp` (divisão de perspectiva/Q), que fica para o próximo lote.

### M11: a composição do mundo (2026-12-18)
Medido no harness `OPENRAC_SOFT_GL`: o present final lê o framebuffer 1
(1280x960) e o lote do céu desenha **no mesmo framebuffer 1** - o caminho do
mundo chega ao alvo apresentado. O que se vê preto nos primeiros frames é a
tela do texto legal, que desenha um fundo preto sobre ele; o dump passou a
amostrar 1 a cada 30 presents (não só os 20 primeiros) para pegar a fase 3D
depois da abertura.

### O bug que mantinha o mundo errado: instancing e offset dos índices (2026-12-18)
Com o harness do M11 já rodando, dois bugs do soft GL explicavam a cena escura e
trocada:
- **Atributos por instância**: `read_attribute` tratava um atributo com divisor
  como "um valor a cada N vértices"; o GL diz que ele avança a cada N
  **instâncias**, com o mesmo valor em todos os vértices de uma. Como o desenho
  instanciado era um laço de `glDrawArrays`/`glDrawElements` sem número de
  instância, a matriz de modelo, a cor, o tint e a luz de cada instância saíam
  errados (a cor de vértice lia zero). O número da instância agora atravessa
  draw → vertex shader → leitor de atributo.
- **Offset dos índices**: `glDrawElements` ignorava o offset de bytes passado
  quando há element buffer ligado, então todo desenho indexado com
  `first_index` lia a geometria do começo do buffer. Corrigido com o offset e o
  tamanho restante.
Depois dos dois, o harness do M11 (render_scale 25% para iterar rápido) desenha
a cena do título em software: campo de estrelas, o arco com as luzes ciano e a
geometria da cenografia. O que ainda falta de cor/brilho é diferença de shader
contra a referência OpenGL, não mais geometria perdida.

### Clipping de near plane (2026-12-18)
O rasterizador não recortava triângulos que cruzam o plano próximo: um vértice
atrás da câmera (w <= 0) projetava para o lado errado e cobria o quadro inteiro
(o terreno aparecia como uma parede gigante). O soft GL agora:
- guarda o espaço de clip no vertex shader e faz a divisão perspectiva na
  transformação de janela;
- recorta o triângulo contra w >= 1e-4 (Sutherland-Hodgman, atributos lineares
  no espaço de clip, até 4 vértices → leque de triângulos);
- limita a profundidade da janela a 0..1.
Resultado no harness do M11 (25% de resolução interna para iterar): a cena do
título inteira é desenhada pelo caminho em software - planeta, estrelas,
construções, arco, rochas, arbustos, atmosfera - faltando o logotipo e o Ratchet
(mobys do mesh completo) e diferenças finas de cor.

### O harness do M11 ganha pad roteirizado (2026-12-18)
Sem pad, o harness do frontend parava na tela do texto legal. O `OPENRAC_SOFT_PAD`
agora vale também com `OPENRAC_SOFT_GL` (antes do pad da janela: uma corrida sem
controle real ainda anda pelo fluxo do jogo). Com o roteiro do console
(start, cross, cross) o harness chega ao menu do memory card sobre a cena 3D
desenhada em software; os painéis do menu ainda saem listrados (textura do
menu, a investigar).

### Filmes no console (2026-12-18)
O player de PSS do port agora roda também no build do 360 (`OPENRAC_MOVIES` ligado
para o alvo xsdk, `openrac_media` linkado): o filme é decodificado do disco, cada
blank é desenhado no display do console pela mesma escala/tiling do replay
(`openrac::replay::show_movie`) e o ritmo é o do jogo. O som do filme fica
silencioso por enquanto (não há `AudioOutput` do port no 360; o relógio usa os
blanks). Qualquer falha (sem disco, filme vazio) retorna como se tivesse sido
pulado, como antes. O `--skip-movies` continua sendo só uma opção de execução -
o XEX não a embute.

### Nitidez do texto (2026-12-18)
O log do XEX com filmes mostrou o texto passando pelo kernel vetorizado
(39.346 de 39.552 fragmentos no frame 121) e o usuário notou o texto menos
nítido. Para eliminar a diferença entre o Altivec real e a emulação:
- `ftoi` no 360 faz `vec_trunc` antes da conversão (o arredondamento do
  `vec_cts` do hardware deixa de importar);
- o alpha test compara em float (`a + 0.5` contra a referência inteira), sem
  conversão para inteiro, nos dois caminhos - mesma decisão por pixel.

## 2026-12-18 · Sessão 78 — Filmes no console, nitidez do texto e fechamento

### Objetivo
Fazer o XEX do console exibir os filmes de abertura e as imagens do menu, e
consolidar o que a sessão mediu.

### O que foi feito
- Player de PSS do port no 360 (`OPENRAC_MOVIES` no alvo xsdk + `openrac_media`):
  decodifica do disco e desenha cada blank no display pela escala/tiling do
  replay (`openrac::replay::show_movie`), com o ritmo do jogo; som silencioso.
- `--skip-movies` é só uma opção de execução: o XEX não a embute.
- Pad roteirizado no harness do frontend (`OPENRAC_SOFT_PAD` com
  `OPENRAC_SOFT_GL`).
- Nitidez do texto: `ftoi` do 360 com `vec_trunc` explícito antes da conversão,
  e alpha test comparado em float (`a + 0.5` contra a referência) nos dois
  caminhos.
- Lote do kernel vetorial: alpha test, source scale, filtro linear, wrap repeat
  e blend pré-multiplicado no fill; testes bit a bit no PC.
- Correções do soft GL que destravaram o mundo no harness: instancing por
  instância, offset dos índices no element buffer, clipping de near plane.

### Descobertas
- O jogo desenha o mundo pela trilha da cena (`LevelScene`), não pelos world
  renderers soltos; o replay 2D não pode desenhar a saída da VU1 (XGKICK).
- O caminho do mundo chega ao framebuffer apresentado (FBO 1) no harness: não
  falta composição, faltam os shaders da cena.
- Com os filmes tocando, a linha do tempo do jogo muda e os checksums entre
  corridas antigas e novas não são comparáveis (só o frame 1 bate).

### Decisões
- ADR-012: o M11 segue o renderer da cena do jogo, exercitado pelo harness
  sobre o soft GL.

### Pendências
- P26 (shaders da cena no soft GL), P27 (blend pré-multiplicado no texturizado),
  P28 (perspectiva no kernel), P29 (som dos filmes no 360).
- Validar no console a nitidez do texto do XEX de `470eb55` e medir o ganho do
  VMX com `OPENRAC_VMX=0`.

## 2026-12-18 · Sessão 79 — P13/P14: conversores restantes e o float do EE

### Objetivo
Retomar as pendências do DEVLOG/STATUS: fechar os conversores de endianness que
faltavam no M8.2 (P13) e documentar o que se sabe do FPU do EE (P14).

### O que foi feito
- **P13, conversores em bloco:** escritos os `byte_swap` que faltavam para os
  records lidos pelo `ByteView`: `CamRecord`, `ChunkHeader`, `DirLightSet`,
  `FxEntry`, os dois `FxTextureEntry`, `GadgetEntry`, `LevelCoreHeader` (com o
  `ArrayRange`), `MobyClassHeader`, `MobyFrameHeader`, `MobyPacketEntry`,
  `MobyScaleRecord`, `MobyTrans`, `MobyTransRecord`, `Shape`, `ShrubInstance`,
  `ShrubPacketEntry`, `SkyClusterHeader`, `SkyTextureDef`, `SkyVertex`,
  `TfragLight`, `TieAdGifs`, `TieDinkyVertex`, `TieFatVertex`, `TieInstance` e
  `TiePacketHeader`, seguindo o estilo dos existentes (campo a campo, aninhados
  por `byte_swap`).
- **Varredura de fechamento:** cruzei todo `read<T>`/`read_array<T>` do port
  com os `byte_swap` existentes. O que resta sem conversor é só escalar
  (`from_le` genérico), `Vec4`/arrays (a sobrecarga de `std::array` converte
  elemento a elemento) e records só de bytes (`MobyMatrixTransfer`,
  `OcclusionMask`, `SkyFace`, `SkyVertexAttr`, `TfragRgba`, `TieStrip`,
  `TieUnpackHeader`).
- **Checagem mecânica de campos:** comparei, por script, os campos de cada
  struct com os tocados pelo seu conversor; os únicos "faltantes" são de 1 byte
  (que não troca), o que confirma os conversores grandes (`LevelCoreHeader`,
  `MobyClassHeader`, `TieInstance`, `TfragHeader`...).
- **P13, base direta:** `mods.cpp` e `asm_part.h` são não-boot no 360 - não há
  carregamento dinâmico de mods no console (o shim de `dlfcn.h` é stub) e o
  `asm_part.h` só existe para as partes em Android - então não há o que
  corrigir ali. `front_end.c` já tinha ido para `G()` na sessão 70.
- **P14:** `docs/10-arquitetura/FLOAT-PS2.md` separa os modelos: o do FPU do EE
  (segundo o PCSX2, S19: denormais zerados na entrada e na saída, inf/NaN
  tratados como ±maior finito, estouro saturado, div/sqrt com um
  arredondamento do host), o do VU (o do port, validado pelos bytes do jogo) e
  o nosso `rac::ps2float` (IEEE de referência, para os testes da plataforma).
- `docs/10-arquitetura/ENDIANNESS-M8.md` e as pendências P13/P14 atualizados.

### Descobertas
- A lista do `ENDIANNESS-M8.md` estava defasada: muitos conversores já existiam
  (`LevelHeader`, `TieClassHeader`, `TfragHeader`, `SkyHeader`,
  `ShrubClassHeader`, `MobyVertexTableHeader`, `SoundDef`...). O que faltava
  era um conjunto menor do que o documento dizia.
- Um teste dos conversores no host não é possível de forma fiel: no host
  little-endian o `memcpy` já entrega o valor certo, e forçar o swap daria
  conversão dupla (o teste válido é em big-endian: o console).
- O PCSX2 modela o EE sem denormais e sem inf/NaN, com saturação - mais perto
  do modelo do port do que do nosso `ps2float` IEEE.

### Validação
- PC (`/tmp/opencode/port-build`): build completo dos alvos tocados (437
  arestas, `openrac-rac1-pal` e os testes linkados); 27 testes passam;
  `sky_chain` sai com 77 (skip: precisa dos dados do jogo).
- 360 (`/tmp/opencode/port-build-360b`): `openrac-rac1-pal` linka (73/73) com
  os conversores no caminho big-endian.
- Sem console nesta sessão: o carregamento de um nível sem corrupção (critério
  do M8) segue pendente.

### Pendências
- P13: validar no console um nível carregado sem corrupção (depende do
  renderer).
- P14: confirmar o FPU do EE em hardware (um PS2); TBD.

## 2026-12-18 · Sessão 80 — 16:9 no replay e upscale bilinear

### Objetivo
Atender ao retorno do teste no console do XEX de `470eb55`: a nitidez continua
baixa (quadriculado) e a imagem sai em 4:3; o port deve ser 16:9.

### O que foi feito
- **Diagnóstico:** o present do replay ajustava o quadro 512x448 pela altura
  (822x719) dentro do display 1280x720 e o upscale era nearest - o
  "quadriculado" é o fator 1,6 do nearest sobre o 2D de 512x448 do jogo.
- `soft_present.cpp`:
  - escala **bilinear** em dois passes (cada linha fonte interpolada nas colunas
    uma vez; depois a interpolação vertical), com mapeamento pelo centro do
    pixel e bordas clampadas;
  - o aspecto do quadro virou parâmetro da escala (não mais o 512/448): o
    buffer é mostrado como a televisão mostra (4:3 ou 16:9);
  - aspecto do replay em **16:9 por padrão**, com `OPENRAC_SOFT_ASPECT=4:3`
    (ou `WxH`/razão) para trocar; `picture_aspect()`/`set_picture_aspect()` na
    API do replay;
  - o dump do display apresentado (`replay-NNNN-display.ppm`) no harness do PC,
    que antes só gravava o frame 384x336 e não exercitava a escala.
- `game_host.cpp`: sem janela, `openrac_game_picture_wider` abre a câmera por
  `aspecto / (4/3)` (o 16:9 abre 4/3 na horizontal): o mundo, quando o
  renderer da cena desenhá-lo, sai hor+ em vez de esticado.
- Filmes seguem em 4:3 (conteúdo de televisão).

### Descobertas
- A baixa resolução de origem (512x448 do 2D do jogo) não muda com filtro: o
  bilinear tira o grid do nearest, não cria detalhe.
- O 2D do jogo é diagramado para 512x448: esticado a 16:9, os glifos ficam
  ~1,33x mais largos. O conserto definitivo é desenhar o 2D na resolução da
  janela (caminho do frontend/M11), o que o replay não faz.
- Sem janela, o módulo `settings` não existe no build do console
  (`settings.cpp` é do build da janela): o aspecto do display pertence ao
  replay, não às settings.

### Validação
- PC (harness do replay, 600 frames, pad roteirizado): PPM do display conferido
  em 16:9 (preenche 1280x720) e em 4:3 (960x720 com barras), texto suave.
- PC e 360: os três builds compilam os arquivos tocados; `openrac-rac1-pal`
  linka no 360.
- XEX empacotado na pasta de jogo (26,9 MB, título `4F520001` "OpenRAC Rac1
  PAL"), do commit `87550f6`.

### Pendências
- P30: validar no console o XEX desta sessão (aspecto, nitidez e o tempo de
  escala no log) e decidir o default (16:9 esticado × 4:3 até o M11).
- P26 segue: os shaders da cena no soft GL são o caminho da nitidez e do
  widescreen nativos.

## 2026-12-18 · Sessão 81 — Lote de pendências: P24, P27 e P09

### Objetivo
Fechar o lote de pendências anunciado na sessão 80, além do 16:9/bilinear.

### O que foi feito
- **P27 (fechada):** conferido - o kernel vetorial já aceita o blend pré-multiplicado
  (`kernel_reason`) e o `test_soft_raster` compara VMX × escalar bit a bit no fill e no
  texturizado (sessão 78). A pendência estava defasada.
- **P24 (fechada):** no host de 32 bits (`/tmp/opencode/port-build-32`) os cinco testes
  passam (`runtime`, `expanded_memory`, `ee_ops`, `guest_split`, `memory_elf`):
  - `guest_split`: o modo `traced` lia a primeira página não mapeada da reserva de 4 GB
    (soft faults), que não existe no modelo de janelas - o trecho fica sob
    `#if !OPENRAC_32BIT`;
  - `memory_elf`: o `check_ram_without_aliases` esperava o fallback sem aliases, mas o
    modelo de janelas sempre tem aliases; e a reserva de 4 GB é só do modelo plano
    (`create_without_address_space` fica sob `#if !OPENRAC_32BIT`).
  - No build de 64 bits os mesmos testes continuam passando.
- **P09 (fechada):** `tools/elf2xex.py` vendorizado do xsdk (MIT, copyright Mena, aviso
  completo no arquivo) e `tools/test_elf2xex.py` com a fixture ELF mínima
  (`tools/testdata/elf2xex/minimal.elf`): XEX2 gerado, determinístico, título no XEX e
  entrada inválida recusada.
- Patch `0003-xsdk-host-gaps.patch` regenerado com tudo o que está em `port/`
  (conversores do P13, aspecto/bilinear e os testes de 32 bits), verificado aplicando
  sobre HEAD + 0001 + 0002 e comparando a árvore.

### Descobertas
- O P28 (perspectiva/Q no kernel vetorial) perdeu prioridade: os logs do console não
  mostram fragmentos no caminho geral nos frames medidos (todas as razões em 0).

### Validação
- 32 bits no host: 5/5 testes PASS.
- 64 bits: `guest_split` e `memory_elf` PASS.
- `python3 tools/test_elf2xex.py`: 4 testes OK.

### Pendências
- P28, P26, P29, P30 (console), P23, P22, P21, P16, P15, P14, P13 (nível no console),
  P12, P18, P10, P06, P05, P04.

## 2026-12-18 · Sessão 82 — Lote de fechamento: P04, P05, P15 e P21

### Objetivo
Continuar o lote de pendências até fechar as que são fecháveis nesta máquina.

### O que foi feito
- **P05 (fechada):** o caminho do renderer foi decidido no ADR-007 (C, 2026-12-16); o registro
  estava defasado.
- **P04 (fechada, fora do escopo):** o escopo é o PAL v2.00 (a USA foi descartada no P02);
  reabrir se a USA voltar.
- **P21 (fechada, nada a implementar hoje):** inspeção do uso de 128 bits: nem o código gerado
  nem o C à mão fazem aritmética - o tipo só carrega valores (16 bytes alinhados, copiados
  inteiros) e os cortes para inteiro da máquina vão por `openrac_low_u32/u64` (`memcpy` do
  início + `bswap` no BE), exercitados pelo jogo no console. Risco documentado: no 360 o tipo
  é `_Complex double`, então uma soma/multiplicação futura compilaria com semântica de
  complexo - reabrir e implementar os helpers antes disso.
- **P15 (fechada):** `tools/rac_toc.py` passou a sondar o tamanho dos lumps só-LBA
  (espelho do `probe_lump_size` do port, `port/assets/disc/toc.cpp`) e o `tools/extract_toc.py`
  usa o tamanho sondado, marcando no manifesto quando ele veio do header.
  - No ISO PAL: 5.972 referências sondadas (854 globais + 5.118 de áudio dos níveis), **0 sem
    tamanho**, ~775 MiB no total (4.843 exatas pelo header, 275 de um setor).
  - Validação sem extrair: os lumps globais ordenados por LBA encostam: 1.579 dos 1.580 pares
    com o fim calculado igual ao próximo LBA, 0 sobrepostos.
  - A extração continua bloqueada por espaço: 2,9 GB livres, abaixo do piso de 3 GB do
    extrator (P10/P12).
- `tools/test_rac_toc.py`: 4 testes do probe (VAG, WAD, desconhecido, leitura curta).

### Validação
- `python3 tools/test_rac_toc.py`: 4 testes OK.
- `extract_toc.py --only global --dry-run`: 1.581 referências com tamanho, 0 sem.

### Pendências
- P06, P10, P12, P13, P14, P16, P18, P22, P23, P26, P28, P29, P30.

## 2026-12-18 · Sessão 83 — P26/P23: inventário do mundo no soft GL e o que falta

### Objetivo
Fechar P26 (shaders da cena no soft GL) e P23 (janela do frontend no 360).

### O que foi descoberto
- O harness do M11 precisa de `--data` na **raiz do pacote** (onde `iso_data/` e
  `port/pal/` convivem), não em `port/pal`: com o caminho errado o jogo não acha o
  nível (`level 0: cannot read .../port/pal/level_00/manifest.json`).
- `--level 99` não carrega a cena do título (não há `level_99` no disco): o título
  vem do fluxo normal de boot.
- Corrida do nível 2 (40 frames, soft GL, debug): os programas que a cena pede e
  o soft GL **não tem**: `mesh`, `mesh (solid)`, `mesh (probe coverage)`,
  `mesh (solid, probe coverage)`, `mesh (cheaper probe light)`, `mesh depth`,
  `mesh depth solid`, `opaque moby colour`, `effect`, `effect untextured`,
  `effect tested quads`, `opaque effects depth`, `shadow volumes` e
  `shadow composite` (além do imgui da UI de debug). Hoje desenham o `sky` e as
  variantes estáticas de cor (`solid static colour`, `alpha static colour`); o
  `direct` desenha o 2D.
- Os logs da referência OpenGL (2026-12-17) mostram que o título usa ainda
  `static translucent colour`, `opaque moby colour` e `mesh`.
- **Bloqueio técnico do mesh completo:** a paleta de skinning é uma textura
  **RGBA32F**, mas o `TextureObject` do soft GL guarda um u32 por texel (o
  formato das texturas do GS): o `upload_pixels` copia só 4 dos 16 bytes de cada
  texel. Antes do mesh com skinning é preciso um caminho de textura float no
  soft GL.
- **P23:** a janela do frontend no 360 não é um ajuste. A
  `openrac::platform::Window` é SDL3 (`port/platform/window.cpp`, 1.544 linhas,
  contexto GL/Vulkan) e o frontend ainda usa `SDL_Window*` direto (input,
  interpolação, frontend). Uma implementação xsdk teria de cobrir ~20 métodos,
  apresentar o soft GL no display e ler o pad, e isolar os pontos SDL.

### Conclusão
Os dois não fecham numa sessão: o P26 é o marco M11 inteiro (14 programas do
mundo, mais a textura float) e o P23 é uma porta de plataforma. O trabalho
segue a partir daqui:
1. P26: textura float no soft GL, depois o núcleo do mesh completo (skinning,
   light sets, luzes pontuais) e as variantes, uma a uma, comparando PPM com a
   referência OpenGL.
2. P23: janela xsdk mínima (tamanho do display, swap pelo display, pad) com o
   frontend compilado no build do 360, isolando os usos de SDL.

### Pendências
- P26, P23 (em andamento), P30, P13, P14, P28, P29, P16, P18, P06, P10, P12.

## 2026-12-18 · Sessão 84 — P26: textura float e o mesh de moby no soft GL

### Objetivo
Seguir o P26 pelo núcleo do mesh completo.

### O que foi feito
- **Texturas float no soft GL:** `TextureObject` ganhou um armazenamento de quatro
  floats por texel, preenchido quando o upload é `GL_RGBA`/`GL_FLOAT` (a paleta de
  joint do skinning, `GL_RGBA32F`), com `glTexSubImage2D` atualizando nele e o
  `texel_fetch4` lendo-o; o `texel_fetch` de u32 passou a limitar pelo tamanho.
- **Programa `MeshMoby`** (a variante "opaque moby colour" das receitas):
  - classificação pelo texto: `OPENRAC_COLOUR_SPECIALISED` nas duas etapas, sem
    `OPENRAC_STATIC_COLOUR` e sem `OPENRAC_EARLY_LIGHTING`;
  - vertex `run_mesh_moby_vertex`: skinning pela paleta (`joint_matrix` com
    `texelFetch` de 4 colunas), light sets com cross-fade e o clamp de costas,
    luzes pontuais, cor de glow, e o par de fog em espaço de tela;
  - fragmento `program == 4` no rasterizador: texel x cor do vértice x material,
    descarte dos vértices de glow e do cut-out < 0,99, sol fixo e fog, alpha 1.
- O harness do nível 2 rodou sem crash e "opaque moby colour" saiu da lista de
  programas pulados.

### Descobertas
- O inventário do nível 2 no soft GL (log com `OPENRAC_SOFT_GL_DEBUG`) ainda
  pede: `mesh`, `mesh (solid)`, as três variantes de probe, `mesh depth`,
  `mesh depth solid`, `effect` (3 formas), `opaque effects depth`,
  `shadow volumes` e `shadow composite`.
- O `--data` do harness é a raiz do pacote (com `iso_data/` e `port/pal/`), e o
  `--level 99` não existe no disco (o título vem do boot normal).

### Pendências
- P26: falta a validação visual do moby (uma corrida longa até o desenho), o
  "mesh" geral, as variantes de probe, os programas de profundidade, os efeitos
  e as sombras.

## 2026-12-18 · Sessão 85 — P26: o mesh geral no soft GL

### Objetivo
A próxima família do P26: o "mesh" completo (a variante geral das receitas).

### O que foi feito
- **Programa `Mesh`** no soft GL:
  - classificação pelo texto: `v_fog_w` no vertex, `out_colour` no fragmento, sem
    `OPENRAC_COLOUR_SPECIALISED`, sem early lighting e sem enhanced rendering;
  - o vertex é o mesmo do moby (`run_mesh_moby_vertex`), agora com o parâmetro que
    liga o **passe metal**: coordenadas de textura do normal em espaço de olho
    (esfera), alpha pelo `shine distance`, e o caso do vidro fino;
  - o fragmento (programa 6) segue o `mesh.frag`: descarte por passe
    (glow/efeito/opacidade/translúcido), o passe de efeito com o corte por
    `effect_reference` e o additive, sol fixo só no passe normal, fog, e alpha
    da fonte nos passes de alpha.
- `DrawState::Mesh` ganhou `effect_additive`; o `draw_state()` lê o uniforme.

### Validação
- Harness do M11 no PC (640x360, `render_scale = 25`, `msaa = 1`, aspecto
  16:9, `--skip-movies`): a cena do título usa `direct`, `sky`, `solid static
  colour`, `alpha static colour`, `static translucent colour, full probe
  light`, `opaque moby colour` e `mesh`; o frame dumpado (300) mostra o
  logotipo e a cenografia desenhados pelo soft GL, em 16:9 sem distorção
  evidente.
- O build do harness linka com as mudanças.

### Pendências
- P26: variantes de probe (`mesh (probe coverage)`, `mesh (solid, probe
  coverage)`, `mesh (cheaper probe light)`), profundidade (`mesh depth`,
  `mesh depth solid`), efeitos (`effect`, `effect untextured`, `effect tested
  quads`, `opaque effects depth`) e sombras (`shadow volumes`,
  `shadow composite`).

## 2026-12-18 · Sessão 86 — P26: a variante translúcida estática

### O que foi feito
- Achado no inventário do título: a variante "static translucent colour, full probe
  light" caía na classificação de mesh alpha, mas nela o `translucent_pass` foi
  transformado em constante pelo `shader_constants` (`const int translucent_pass = 1;`),
  então `glGetUniformLocation` devolvia -1 e o soft GL lia 0: os descartes e o alpha do
  passe translúcido ficavam errados.
- `ProgramKind::MeshTranslucent` novo, reconhecido pela constante no texto do
  fragmento; o `draw_state()` força `mesh.translucent_pass = 1` para ele.
- Build do harness verde; o frame 300 mudou levemente (34.180 bytes contra 34.373) com a
  correção.

### Nota
- A comparação automática com o build de referência OpenGL não foi feita nesta rodada:
  o binário de referência em `/tmp/opencode/port-build` está defasado em relação à
  árvore (o shot no tick 300 não é escrito), e reconstruí-lo custa um build inteiro.
  A validação visual foi a do harness em software (o título desenhado com todos os
  programas que ele usa).

## 2026-12-18 · Sessão 87 — P26: os programas de profundidade do mesh

### O que foi feito
- Os programas de depth prepass reconhecidos: `MeshDepth` ("mesh depth") e
  `MeshDepthSolid` ("mesh depth solid").
- `run_mesh_depth_vertex`: o mesmo skinning do caminho de cor (a posição do
  depth tem de bater exatamente com a do passe de cor), e, na variante não
  sólida, `v_uv`, `v_alpha` (pela light texture ou pela cor do moby) e `v_glow`.
- Programas 5 (sólido: sem textura e sem descartes) e 7 (alpha: descarta como o
  passe de cor faria - glow e opacidade/cut-out). O passe de profundidade não
  escreve cor (o renderer desliga a máscara de cor), então só o depth importa.
- Build do harness verde.

### Pendências
- P26: variantes de probe, efeitos (`effect`, `effect untextured`, `effect
  tested quads`, `opaque effects depth`) e sombras (`shadow volumes`,
  `shadow composite`).

## 2026-12-18 · Sessão 88 — P26: o título do soft GL contra a referência OpenGL

### O que foi feito
- Rebuild do build de referência (`/tmp/opencode/port-build`, OpenGL real sob Xvfb) e shot no
  mesmo tick do harness de software: `OPENRAC_SHOT="300:..."`, `--settings` com 640x360,
  `render_scale = 25`, `msaa = 1`, aspecto 16:9 e `--skip-movies`.
- Comparação do frame 300 (160x90 nos dois): diferença absoluta média de **2,8/255**; 69,7% dos
  pixels diferem, mas quase todos por pouco, nas bordas e detalhes (o mapa de diferença é
  quase todo preto). O caminho em software reproduz o título da referência.

### Descobertas
- O shot do `OPENRAC_SHOT` só é escrito quando o tick passa do período: com 400 frames a
  referência ainda não chegava ao tick 300; 2000 frames chegaram (35 fps no PC).

### Pendências
- P26: efeitos, sombras e variantes de probe (faltam no caminho em software).

## 2026-12-18 · Sessão 89 — P26: os efeitos no soft GL

### O que foi feito
- `ProgramKind::Effect`: `effect.vert` (posição pelo `view_projection`, `stq`, a cor do chip
  vezes o w do clip e o par de fog em espaço de tela) com o fragmento direto, a cor dividida
  por w a cada pixel (o GS sombreia linearmente na tela).
- `Vertex` ganhou `colour_w`; `DrawState`, o indicador `effect`.
- A classificação é restrita às variantes simples: sem pair, sem material/posição estendida,
  sem o fragmento fixo; as demais caem em `None` e continuam puladas.
- Regressão medida: o frame 300 do título ficou idêntico ao anterior, e o harness linka.

### Pendências
- A validação visual dos efeitos (partículas) precisa de uma corrida de nível, não do título.
- P26: sombras (`shadow volumes`, `shadow composite`) e as variantes de probe.

## 2026-12-19 · Sessão 90 — P26: stencil no soft GL e as sombras

### Objetivo
Seguir a ordem das sombras do handoff: primeiro o stencil no soft GL (os shadow
volumes contam no stencil e o alvo só modelava cor e profundidade), depois os
programas `shadow volumes` e `shadow composite`.

### O que foi feito
- **Stencil no soft GL** (`soft_gl.cpp`, `soft_raster.{h,cpp}`):
  - `RenderbufferObject` e `TextureObject` guardam uma imagem de stencil quando o
    formato carrega bits de stencil (`GL_DEPTH24_STENCIL8`, `GL_DEPTH32F_STENCIL8`,
    `GL_DEPTH_STENCIL`; o alvo do port usa o primeiro, ou o segundo com o depth
    preciso); `glRenderbufferStorage` e `glTexImage2D` as alocam;
  - `StencilView`/`stencil_view()` leem o stencil do attachment de profundidade do
    FBO (nenhum no framebuffer padrão, como na tela);
  - estado: `glStencilFunc`, `glStencilOpSeparate` (por face) e `glStencilMask`
    deixam de ser stubs; `glClear(GL_STENCIL_BUFFER_BIT)` limpa respeitando a
    máscara de escrita e o scissor (que agora vem de `glEnable(GL_SCISSOR_TEST)`,
    não de um campo nunca escrito);
  - rasterizador: o teste de stencil roda antes do de profundidade, com as
    operações da face do triângulo (frente/trás pela ordem dos vértices), e
    `GL_KEEP/ZERO/REPLACE/INCR/DECR/INVERT/INCR_WRAP/DECR_WRAP`; a operação de
    "passou" só é gravada se o fragmento sobrevive (descarte não escreve stencil),
    como no GL. Os caminhos rápidos (fill constante e kernel vetorial) ficam
    desligados quando o stencil está ligado.
- **Programas de sombra** (`soft_program.h`, `soft_gl.cpp`):
  - `ShadowVolume`: `shadow.vert` (a view-projection e o capo distante mantido no
    plano distante, `max(z, -w)`) + `shadow.frag` (preto na opacidade do passe);
  - `ShadowComposite`: `shadow_composite.vert` (triângulo de tela cheia pelo
    `gl_VertexID`) + o mesmo fragmento;
  - a opacidade (`uniform float opacity`, 32/128 no passe) vira o alpha do
    fragmento nas unidades do chip.
- **Teste** (`test_soft_gl.cpp`): um alvo fora da tela com renderbuffer
  depth-stencil; o volume atrás da profundidade incrementa a face de trás (e uma
  face da frente à frente mantém 0); o composite com `GL_NOTEQUAL 0` escurece só
  a metade contada; um count exato de 2 é conferido com `GL_EQUAL`; a máscara de
  escrita (`0x0f` com `GL_REPLACE` de 0xa5 guarda 0x05) também.

### Descobertas
- A classificação por texto precisa ser estrita: a primeira versão
  (`view_projection` + `max(gl_Position.z` + `opacity`) classificou uma variante
  do mesh como `shadow volumes` (ela tinha `opacity` no fragmento). O fragmento
  da sombra é reconhecido agora por não ter nenhum varying (`v_`), e a corrida do
  nível 2 não mostra mais o falso positivo.
- O harness de nível a 25% de escala roda a ~2 fps com o mundo inteiro desenhado
  (antes era 56 fps com quase tudo pulado); com o pad roteirizado a corrida de
  1200 frames não terminou em 15 min. Chegar ao passe das sombras em jogo pede
  uma corrida longa (ou o console).

### Validação
- `test_soft_gl` (agora com o stencil e as sombras), `test_soft_raster` e
  `test_soft_vif` PASS no PC.
- Build do harness (`/tmp/opencode/port-build-front-soft`) e o do 360
  (`/tmp/opencode/port-build-360b`, com o caminho Altivec do rasterizador)
  linkam.
- Nível 2 no harness: `shadow volumes -> known` e `shadow composite -> known`,
  420 frames sem crash.

### Pendências
- P26: validar o passe das sombras em nível (com o herói em jogo) e as variantes
  de probe restantes.
- O `test_direct_soft` recompilado falha em "the sprite drew red inside" também
  com os binários antigos: falha de ambiente do build de referência (defasado),
  não do stencil.

### Continuação da sessão 90 — os programas de profundidade e a corrida em nível
- **Classificação dos depth programs corrigida** (`soft_gl.cpp`): `mesh depth` e
  `mesh depth solid` caíam em `none` porque a checagem excluía `surface_normal` por
  texto - e esse identificador está no fonte mesmo sob `#ifdef OPENRAC_DEPTH_NORMALS`.
  O discriminador passou a ser o define `#define OPENRAC_DEPTH_NORMALS 1`, que só a
  variante com normais recebe. No harness: `mesh depth -> known` e `mesh depth solid
  -> known`; os PPMs antes/depois (420 frames) são **idênticos**, porque o prepass não
  é usado nesta configuração.
- **Teste no `test_soft_gl`**: os dois depth programs num alvo real - o sólido escreve
  só a profundidade (a cor fica intacta com a máscara desligada) e o de alpha descarta
  o cut-out abaixo do limiar e mantém o texel opaco.
- **Entrar direto num nível**: `OPENRAC_DIRECT=1` com `--level N` vai do título ao
  nível sem menus (`rac1_start_level`). Com `--no-card`, o nível 2 carrega
  ("now playing level 2", "drawing level 2 natively (323 models)"), mas o primeiro
  frame do mundo leva minutos: a 10% de escala interna a corrida fez 1172 frames em
  30 min (~1 a 7 fps) sem chegar a um frame completo com o herói. O passe das sombras
  em jogo não foi observado; a validação em nível segue dependendo do console.

### Console (XEX de 9bda93f, log de 2026-12-19 03:16) — filmes tocam, crash ao voltar
O usuário rodou o XEX de 9bda93f no console. O que ele viu:
- vídeos de abertura (Sony/Insomniac) em 4:3, sem problema;
- `Press Start` e a tela de yes/no (memory card) desenhados, mas com **fundo preto**
  (só o texto) - é a limitação conhecida do replay de fundir display e draw buffer:
  a picture aparece num frame e o jogo não a reenvia;
- leves distorções de alinhamento de pixel e o padrão de linhas horizontais/verticais
  invisíveis que deformam o conteúdo (o 2D é de 512x448 esticado; P30);
- pela primeira vez passou do yes/no: ~3 filmes de personagem tocaram (visual
  perfeito, mas 4:3 e framerate baixo) e, ao voltar deles, o jogo fechou para o dash.
O log traz o fault:
`fault 0xC0000005 at 0x832C9FC4, instruction 0x832C9FC4, return 0x832CB670`, na
`func_L00_00244AE0` (código do jogo gerado, programa L00), logo depois de
`level program 0: 789 functions and 0 global addresses relocated` e de
`movie returning to game` + 8 ticks. A instrução é `7e 60 1c 2c lwbrx r19,0,r3`
(uma leitura com o helper de endianness) com `r3 = *(r23+3308) + r31`: o ponteiro
da tabela mais um índice veio inválido. O crash será investigado com o harness do
PC (mesmo caminho de início de nível), não nesta sessão. O XEX foi reempacotado
com a árvore atual (9a01bd5).

## 2026-12-19 · Sessão 91 — P31: o crash do console era byte order nas leituras do código de nível

### Objetivo
Retomar o handoff e investigar o P31: o crash no console ao voltar dos filmes, no
carregamento do programa de nível 0 (`func_L00_00244AE0`).

### O que foi feito
- **Análise do fault**: o IAR 0x832C9FC4, desmontado, é o `lwbrx r19,0,r3` do
  caminho comum do `G()`; o LR do relatório (0x832CB670) é exatamente a volta do
  `bl openrac_guest_translate_slow` de 0x832CB66C. Ou seja: o endereço em r31
  estava fora de todas as janelas mapeadas, o caminho lento devolveu NULL e a
  leitura seguinte desreferenciou NULL (o relatório não traz o endereço de dados,
  só o IAR).
- **Pista decisiva**: no console, `level program 0: 789 functions and 0 global
  addresses relocated`; no PC, a mesma linha dá 789 funções e **1523** endereços
  globais. O pareamento de dados lê palavras de instrução do executável e do
  programa de nível com `memcpy` cru: correto no PC little-endian, trocado de
  byte no PPC big-endian. Sem pares de dados, `OPENRAC_LDATA(0, ...)` não move
  nada e o carregador do arquivo de nível lê ponteiros errados.
- **Reprodução no PC**: experimento temporário (revertido) com
  `OPENRAC_SIMULATE_BE_READS=1`, que trocava as palavras do `exe_code` e do
  programa de nível, simulando o que a leitura crua vê no big-endian. O harness
  imprimiu a **mesma** linha (789 funções, 0 globais) e caiu em
  `func_L00_00244AE0` num acesso a 0x47BB635D fora da memória, com o mesmo
  contexto "no level (title or menus)" do console.
- **Correção**: as leituras de palavras do código passam por `openrac_ld_u32`
  (from_le; no-op no PC): `exe_word`, `exe_code_word`, `chunk_word`,
  `matches_at` e a imagem do código estrangeiro em `guest.cpp`, e o cabeçalho de
  seções do programa de nível em `levels.cpp`.
- **Relatório de crash do console**: passa a trazer o endereço acessado e o tipo
  (read/write/fetch) e os registradores r1, r3, r4, r9, r10, r23, r24, r25, r26,
  r28 e r31 (o layout do contexto é o que o probe do xsdk achou: GPR n em
  `0x18 + n*8`, metade baixa em +4).
- `guest_windows.c`: o caminho lento registra (até 8 vezes) o endereço recusado
  e as janelas mapeadas, para o próximo log dizer o endereço sem desmontar nada.
- XEX reempacotado na pasta de jogo (26.968.064 bytes) e patch
  `0003-xsdk-host-gaps.patch` regenerado a partir da árvore (122 arquivos,
  verificado aplicando sobre HEAD + 0001 + 0002 e comparando).

### Descobertas
- O crash não é dos filmes nem do memory card: é o primeiro carregamento de um
  programa de nível no console, que nunca teve a relocação de dados funcionando
  por causa do byte order do host.
- O mesmo erro atingia toda leitura de palavra do código do jogo por `memcpy`
  no big-endian (pareamento de funções e globais, padrões de código).

### Validação
- PC 64 bits: `runtime`, `expanded_memory`, `guest_split`, `ee_ops`, `memory_elf`
  e `rac3_program` PASS; corrida do nível 0 sem crash depois da correção.
- PC com o modelo de janelas (`OPENRAC_32BIT=ON`): os cinco testes do runtime PASS.
- Reprodução do crash no PC com a leitura big-endian simulada (antes da correção).
- Console: **pendente** — rodar o XEX novo; a linha do programa de nível 0 deve
  mostrar as globais relocadas (perto de 1523) e o crash deve sumir.

### Pendências
- P31: validar no console.

### Continuação da sessão 91 — 2ª rodada no console (byte order corrigido) e o hostgen

O usuário rodou o XEX com a correção do byte order. O que o log mostrou:
- `level program -1 for level 0's functions: 926 functions and 1405 global addresses
  relocated` (antes não era possível montar o mapa) e
  `level program 0: 789 functions and 1523 global addresses relocated` (antes **0**;
  no PC, 1523). A leitura do código de nível no big-endian está corrigida.
- O crash seguinte é outro bug do mesmo tema: `fault` em `func_L00_002D1168`
  (atualização de caixotes/nave de Veldin), com o endereço recusado
  `0x40DD8479` = `bswap(0x0184DD40) + 0x78`. O slot de frame do parâmetro
  `moby` foi gravado em ordem nativa (`GREF(gaddr, frame+0) = moby`) e lido
  pelo helper de endianness - no PPC o valor volta trocado. O `moby` real
  (0x0184DD40) aparece intacto em r26 = moby + 0xA6.

### Descobertas
- O `lower.py` do hostgen emitia dois tipos de gravação em memória do guest em
  ordem nativa do host, enquanto as leituras da mesma memória passam pelos
  helpers: o prólogo de parâmetros mantidos no frame (`_mem_text`) e a
  inicialização de locais/estáticos com inicializador (`_store_init`). No PC
  (little-endian) os dois são idênticos; no PPC eles trocam o valor.
- O relatório de crash do console com registradores (r26 = moby + 0xA6) foi o que
  identificou o valor certo e o trocado.

### O que foi feito
- `lower.py`: os dois caminhos passam por `self.store` (`openrac_st_*`); para
  agregados o comportamento fica como era (cópia de bytes).
- Dois testes de regressão no `test_hostgen` (parâmetro e local mantidos na
  memória do guest gravados pelo helper de endianness) - passam.
- XEX do 360 recompilado e reempacotado (26.968.064 bytes).

### Validação
- Hostgen: a suíte inteira em `port/tools/hostgen` com a mudança - 535 testes,
  0 falhas (5 erros de ambiente do `test_retail`, sem relação: `No module named
  'formats'`).
- PC: nível 0 no harness por 600 frames sem crash; `rac1-pal_call_abi` e
  `rac1-pal_host_table` PASS.
- Console: pendente (P31) - rodar o XEX novo.

### P29 — som dos filmes no 360 (implementado, validação no console pendente)

- `xsdk_audio.cpp` passou a guardar o dispositivo do console (um só, aberto no boot) num
  ponteiro global com um mutex no `queue`/`queued_frames`: a thread do mixer e o player de
  filme agora compartilham o mesmo dispositivo. API nova: `openrac_xsdk_audio_push` e
  `openrac_xsdk_audio_queued`.
- `movie.cpp`: no `__XSDK__`, `MovieSound` é um adaptador sobre esse dispositivo (fila e
  contagem de frames), e o bloco de áudio do `hear_and_pick` (antes só do frontend) roda
  também no console. O relógio do filme segue o áudio enfileirado, como no PC. Ganho e
  pause do dispositivo não existem no contrato do console (métodos vazios).
- Filmes são decodificados a 48 kHz (`kMovieOutputRate`) pela própria camada de mídia, que
  é a taxa do dispositivo.
- Build 360 linka; XEX reempacotado. Não há como ouvir o resultado nesta máquina: a
  validação é no console.

### Testes vermelhos do build PC (sessão 91, varredura da suíte)

- `rac1_hud_panels`: o stub do teste não tinha `G`, `openrac_ld_s32` nem `openrac_st_s32`,
  que o `hud_panels.c` passou a usar no M8.2 - o teste nem linkava. O stub
  (`tests/hud_panels_stub/openrac/game_host.h`) agora os define sobre o buffer do
  teste; o teste compila e passa.
- `play_card_test`: não compilava (o `CARD_WORD` virou leitura com helper, não mais um
  lvalue) e, depois de compilar, acusou um bug real: a reescrita do M8.2 expandiu
  `CARD_WORD(x)` como `G(x)`, **sem** o `RAC1_CARD_STATE` da macro. Em `play.c`, o
  registro do card era lido e gravado em `0xC8`/`0x14`/`0xB4`/`0xFC`/`0xDC` (endereços
  absolutos no início da memória do executável) em vez de `0x13D390 + ...`: 16 sítios
  em `card_session` e `start`. Corrigidos para `G(RAC1_CARD_STATE + ...)`; o teste
  passa. Isso afetava o jogo no PC também (não é só endianness), e o teste existia
  justamente para pegar isso.

### Nota de ambiente (sessão 91)

- O build completo do PC não fecha as versões não-PAL: `rac1-ntsc` e `rac1-jp` falham no
  hostgen (`libraries.tsv binds FUN_L18_..., which is no function of this program`) porque
  `games/rac1/ntsc-decomp` é um symlink para o decomp PAL (o único clone nesta máquina).
  Não é código do projeto: o alvo é o PAL v2.00 e o build/dos testes do PAL fecham.

### Desempenho do replay: a escala do display (sessão 91, alvo 16 ms / piso 33 ms)

O alvo do mantenedor para o frame do replay no console é 16 ms (60 fps), com piso de 33 ms
(30 fps). O log do console mede as duas parcelas: desenho de 36 a 241 ms e **escala para
1279x719 em ~124 ms em todo frame** (a escala é constante e não depende do conteúdo).

- `scale_into` (e o layout tiled da Xenos) saiu do `soft_present.cpp` para
  `soft_scale.{h,cpp}`: assim o host testa e mede a escala isolada.
- Otimizações, todas sem mudar um pixel da saída:
  - o layout (taps das colunas e linhas e o offset tiled de cada pixel do display) só
    depende dos tamanhos: é montado uma vez e guardado entre frames (antes, o
    `tiled_offset` era recalculado ~921 mil vezes por frame);
  - o blend por canal em laço virou duas multiplicações empacotadas (cada palavra de
    16 bits carrega dois canais de 8 bits sem estourar: 255*256 < 0x10000);
  - peso 0 pula o blend; os lados pretos e as linhas fora da imagem têm laços próprios
    (sem o teste por pixel do caso geral).
- Teste `test_soft_scale.cpp`: compara a saída nova com a implementação antiga copiada
  inteira (o mesmo layout, o blend por canal em laço), em todas as configurações
  (16:9 e 4:3 do console, filme 512x416, 1:1, tamanhos ímpares) - **todos os pixels iguais**.
- Medido no PC (mesmo `soft_scale.cpp` do console): 384x336 → 1280x720 16:9 de
  **37,2 ms para 7,9 ms (4,7x)**. No console a parcela deve cair de ~124 ms para ~26 ms,
  restando o desenho como a maior parcela.
- Conclusão parcial: a escala otimizada cabe no orçamento, mas o alvo de 16 ms não fecha
  no PPE com o desenho atual; o caminho para o alvo é reduzir o desenho (resolução
  interna) ou levá-lo ao Xenos (GPU).

### O display é write-combined: escala em memória cacheada, cópia sequencial (sessão 91)

O log do XEX com a escala otimizada mostrou 89 ms (de 124), não os ~26 esperados: no console a
escala é limitada pela memória, não pela aritmética. O `xsdk_gpu_alloc` devolve memória
**write-combined** (os docs do xsdk medem 3603 MB/s em stores 32-bit sequenciais contra 185 MB/s
num `memcpy`), e a escala escrevia direto no display, pixel a pixel, espalhados pelo layout
tiled; o cache da imagem ainda lia o display de volta.

- Agora a imagem é escalada num buffer cacheado do host (`r.display`, que já existia como cache)
  e copiada para o display numa passada sequencial de stores 32-bit (`copy_to_display`), no
  `present` e no `show_movie` (filmes).
- O caminho do filme também ganhou o staging: escala cacheada + cópia sequencial.
- O log separa agora o tempo da escala e o da cópia para o display (`... scaling to WxH (N us
  into the display)` e `... showing the kept picture`).
- XEX reempacotado (26.972.160 bytes, 15:44).

### O caminho da GPU: vulkan4xenon validada no build (sessão 91, ADR-013)

O mantenedor apontou o desperdício de rodar só na CPU com a GPU do console ociosa, e pediu
pesquisa nas soluções que a comunidade já tomou. O que a pesquisa achou:
- **vulkan4xenon** (MIT, xenosworks): subconjunto de Vulkan 1.0 sobre a camada GPU do xsdk, com
  40 das 47 linhas de paridade com o D3D9 do console. Shaders SPIR-V viram containers Xenos
  offline ou no console pelo `xost`, com cache.
- **glslang-xenon**: o glslang (GLSL → SPIR-V) rodando no 360.
- **Aurora** (encounter) é a camada GameCube/Wii, não o dashboard nem uma camada de DX9; a
  **aurora-xenon** tem backend vulkan4xenon. O **Dusklight-xenon** roda no console por ela a
  1280x720 com 4x MSAA a 27-30 fps.
- O D3D9 do 360 só existe pelo XDK da Microsoft, fora do projeto.

O que foi feito nesta sessão:
- Clones em `/tmp/opencode/refs`: `vulkan4xenon` e `glslang-xenon` (registrados em
  `SOURCES.md` S26/S31).
- `libvulkan4xenon.a` e o `vulkan4xenon_test.xex` (523 checagens do subconjunto Vulkan)
  construídos contra o xsdk do projeto (`XSDK=out/work/xsdk`).
- O título de teste foi para `out/work/game-packages/Vulkan4xenon Test/default.xex` para
  validar a pilha GPU no console.
- Decisão registrada no **ADR-013**: o desenho do 360 vai para a GPU pela vulkan4xenon;
  `openrac::gl` ganha um backend Vulkan no 360 (o `soft_gl` fica como referência no PC); o
  GLSL montado em tempo de execução é compilado pelo glslang-xenon. P18 fechada, P33 aberta.

### Console: vulkan4xenon validada no hardware (sessão 91)

O título de teste da vulkan4xenon rodou no console RGH: várias telas de teste (composição,
gradiente, transição...) e depois voltou sozinho ao dash. O log
(`out/work/console-logs/vulkanlog/default.log`) fecha com
`tests: 570 passed, 0 failed` e `exit: status 0`. A pilha Vulkan sobre o xsdk sobre a Xenos
está validada no hardware; o backend do nosso renderer pode ser construído sobre ela (P33).

### Crash no boot: os buffers do display são do tamanho tiled (sessão 91)

O XEX de 16:54 caiu logo no boot, dentro do `scale_into` (`stwbrx` em `pixels + 0x385000`).
A causa era nossa: o buffer cacheado da imagem e o staging do filme eram dimensionados
`pitch * height`, mas o layout tiled arredonda a altura para múltiplos de 32
(`xsdk_gpu_resolve_bytes`). No PC o estouro de ~20 mil palavras era silencioso; no console
ele caiu numa página não mapeada, e no harness do PC o buffer `shown` do vsync (1280x720)
corrompia o heap e abortava no `free`.
- Correção: `tiled_words(pitch, height)` nos buffers do replay e do filme (`soft_present.cpp`)
  e o `shown` do harness com a mesma conta (`vsync.cpp`).
- PC: nível 0 por 600 frames sem crash depois da correção; XEX reempacotado (17:10).

### O presente na GPU: primeiro código (sessão 91, fatia 1)

- `tools/port-build/src/gl360/vk_present.{h,cpp}`: o caminho de apresentação pela
  vulkan4xenon com a swapchain do display (instância, dispositivo, superfície
  `VK_KHR_display`, swapchain 1280x720, render pass que limpa a imagem e apresenta). É o
  primeiro uso real da GPU dentro do título; ainda não é chamado pelo replay.
- Compila para `powerpc-xsdk-elf` e entra no build do 360 quando `VULKAN4XENON_DIR`
  está definido; o build linka.
- O próximo passo é ligar o replay ao presente: o replay passa a ser dono do display
  (`RENDERER-360.md`) e o quadro vira textura desenhada na swapchain.

## 2026-12-19 · Sessão 92 — P33/ADR-013: o replay dono do display, o quadro como textura na swapchain

### Objetivo
Fatia (a) do caminho GPU: ligar o `vk_present` ao replay. O replay passa a ser dono do
display (a swapchain da vulkan4xenon é feita dos front buffers do `xsdk_present`) e o quadro
do replay vira uma textura desenhada pela Xenos na swapchain, no lugar da escala em software.

### O que foi feito
- `tools/port-build/src/gl360/vk_present.{h,cpp}`: de "limpa a imagem" para "desenha o quadro".
  A swapchain continua a mesma; entram a pipeline do quad (viewport dinâmico), a textura do
  quadro (`R8G8B8A8_UNORM`, `SAMPLED | TRANSFER_DST`), um buffer de staging mapeado onde cada
  quadro é escrito como bytes R,G,B,A, um sampler linear com clamp, o conjunto de descritores
  e o desenho por frame (barreira de layout, `vkCmdCopyBufferToImage`, render pass que limpa
  de preto e desenha o quad, submit, espera do fence e present).
- A imagem fica no meio do display com a forma de `picture_aspect`: o retângulo é o
  `shown_rect` do `soft_scale` (o mesmo da escala em software), aplicado como viewport e
  scissor dinâmicos - a escala agora é da GPU.
- `tools/port-build/src/shaders/present.vert/.frag` (GLSL) e `present_shaders.h` (SPIR-V
  embutido, gerado): `tools/build_shader_header.py` compila com o glslang do host. A
  vulkan4xenon compila o SPIR-V para microcódigo Xenos no console (xost) e guarda no cache
  (`v4x_set_shader_cache(".")`, a pasta do jogo).
- `soft_present.cpp`: `present_gpu()` (desenha o frame do replay e apresenta pela GPU) e
  `show_movie_gpu()` (o filme como quadro da GPU, 4:3); a conversão RGBA do filme virou o
  `movie_picture`, usado pelos dois caminhos.
- `vsync.cpp`: `present_blank` e `present_movie_frame` tentam a GPU primeiro; a `Display` da
  plataforma só é aberta quando ela falha, então nunca há dois donos do `xsdk_present`.
- CMake: opção `OPENRAC_GPU_PRESENT` (ON; exige `XSDK` e `VULKAN4XENON_DIR`), que define
  `OPENRAC_GPU_PRESENT` no `openrac_renderer_360` e no jogo.
- `tools/fetch-references.sh` e `SOURCES.md`: vulkan4xenon (`077b5e2`) e glslang-xenon
  (`d2f0018`) registrados e restauráveis.
- `0003-xsdk-host-gaps.patch` regenerado da árvore e verificado (aplica sobre HEAD + 0001 +
  0002 e reproduz a árvore exatamente; os `__pycache__` que a versão antiga carregava ficaram
  fora).

### Descobertas
- A swapchain da vulkan4xenon chama o `xsdk_present_open` dentro do `vkCreateSwapchainKHR`, e
  o `vkCreateDevice` chama o `xsdk_gpu_open`: no modo GPU a `Display` da plataforma não pode
  ser aberta, senão os dois disputam o display.
- No subconjunto da vulkan4xenon o `vkAcquireNextImageKHR` ignora o semáforo e o present
  ignora os de espera: como o replay já espera o fence antes de apresentar, sem semáforos é
  o desenho correto (o antigo código passava um semáforo que nunca seria sinalizado).
- O `xsc` do host aceita os dois shaders do presente (vertex sem recursos, fragment com 1
  sampler): o SPIR-V é o que a xost do console vai receber.

### Validação
- PC: `openrac-rac1-pal` linka; o harness do replay roda 600 frames sem crash (58/s).
- 360: `openrac-rac1-pal` compila e linka com o caminho GPU (`vk_present.cpp.obj` no build).
- `xsc` do host: `present.vert.spv` e `present.frag.spv` OK.
- Console: **pendente** — o XEX com o presente na GPU precisa rodar no 360.

### Pendências
- P33: o teste no console desta fatia; depois (b) o raster do replay por Vulkan e (c) o
  renderer da cena no mesmo backend.

### Console (os dois XEX): P31 confirmado e o presente na GPU (sessão 92)

- **XEX de 17:28 (sem GPU)**, `out/work/console-logs/openrac-rac1-pal.log`: a linha
  `level program 0: 789 functions and 1523 global addresses relocated` (a mesma do PC) e a
  corrida inteira sem fault - o crash do P31 não volta. A escala do display mediu
  **43,7 ms** por frame (8,1 ms deles a cópia sequencial para o display), abaixo dos ~89 ms
  da rodada anterior. O desenho ficou em 0,2-0,5 ms na maioria dos frames, com picos de
  **50, 103 e 152 ms** nos frames que rasterizam muito (28k-110k fragmentos) - são esses
  picos a maior parcela restante do P32.
- **XEX com GPU (`default-gpu.xex`)**, `out/work/console-logs/default-gpu.log`: o presente
  assumiu o display - `gpu present: 1280x720 through vulkan4xenon, 3 swapchain images`, com
  a xost compilando os dois shaders no próprio console (298 e 178 us). Nenhuma linha
  `scaling to` nem `showing the kept picture` (a escala em software saiu do caminho), nenhum
  fault, e a tela seguiu a mesma do XEX anterior (relato do mantenedor). A fatia (a) do P33
  está validada no console; o desenho do replay continua no PPE (picos de 146 ms).

### Fatia (b), primeiro passo: o backend Vulkan de `openrac::gl` (sessão 92)

- Investigação: o backend Vulkan do port (`port/renderer/vulkan`, ~36 mil linhas) pede
  Vulkan 1.3, volk e SDL - não roda sobre a vulkan4xenon (Vulkan 1.0). O backend do replay
  é escrito de novo, só com o que o `direct.cpp` usa.
- `tools/port-build/src/gl360/vk_gl.{h,cpp}`: os entry points de `gl.h` do caminho direto
  como comandos Vulkan (um command buffer, submetido em cópias/readbacks), com objetos,
  estado fixo, pipeline (viewport/scissor dinâmicos, blend, profundidade, máscara), texturas
  com staging, samplers, buffers, VAOs, framebuffers, renderbuffers, desenho e leitura.
- Camada de shader por registro de SPIR-V (`register_shaders`, chaveado pelo texto GLSL):
  `tools/build_shader_header.py` (generalizado do antigo `build_present_shaders.py`)
  compila o GLSL com o glslang do host e embute as palavras.
- `test_vk_gl.cpp` no lavapipe: quad texturizado com a orientação certa, tint por push
  constant e scissor - **PASS** (`ctest -R vk_gl`). O `vk_gl.cpp` compila para
  `powerpc-xsdk-elf` contra os headers da vulkan4xenon.
- Falta: o GLSL em runtime no console (glslang-xenon), reflexão de uniforms, stencil,
  leitura de profundidade, instâncias, draws por índice, mais formatos, e ligar o replay ao
  backend.

### Fatia (b): o GLSL em runtime e o par direto pelo backend (sessão 92)

- `vk_gl` ganhou o caminho de compilação: o GLSL do renderer (com os aliases de precisão) é
  transformado para GLSL de Vulkan - samplers com binding, os outros uniforms num bloco de
  push constants com offsets explícitos, iguais nas duas etapas - e compilado pelo
  `set_glsl_compiler`. No PC o compilador é o glslang que o build já traz
  (`vk_gl_glslang.cpp`, duas etapas num programa com `mapIO` para os varyings); no console
  será o glslang-xenon.
- O teste agora compila o GLSL em runtime: o quad texturizado (tint por uniform, scissor) e o
  **par direto real do replay**, composto como o renderer o compõe (`shader_precision_source`),
  que linka pelo backend e tem os uniforms achados nas duas etapas - `vk_gl` PASS.
- O `vk_gl.cpp` compila para `powerpc-xsdk-elf` contra a vulkan4xenon (o compilador de GLSL do
  console é o que falta para o mesmo caminho lá).

### Fatia (b): o renderer direto desenhando pela GPU (sessão 92)

- Teste `direct_vk` (novo): o `DirectRenderer` real sobre o `vk_gl` - os mesmos display lists do
  `test_direct_soft` (sprite, sprite texturizado com textura do chip, transferência de picture),
  com o quadro lido de volta da GPU: **todos os checks de pixel PASS**, iguais aos do caminho em
  software.
- O que a GPU exigiu do backend, além do que o quad já provava:
  - o viewport de altura negativa, porque os shaders do port são escritos para o NDC do GL (y
    para cima), não o do Vulkan;
  - o deslocamento de profundidade no vertex shader (GL -1..1 → Vulkan 0..1), senão o z=-1 do chip
    é cortado pelo depth clip;
  - os blocos de push constants por etapa com nome próprio (dois estágios com o mesmo nome de
    bloco e membros diferentes são recusados no link);
  - a conversão do upload por formato (RGBA/RGB/RG, e os formatos float com o texel do tamanho do
    formato Vulkan).
- `vk_gl` e `direct_vk` PASS no lavapipe; o `vk_gl.cpp` compila para `powerpc-xsdk-elf`.

### A fila da sessão 92: o raster Vulkan no build do 360 e um XEX para o console

Fila: (1) glslang-xenon no build do 360, (2) um dispositivo Vulkan só, (3) ligar o replay ao
`vk_gl`, (4) build, (5) XEX. Feitos 1, 4 e 5 nesta rodada (2 e 3 em parte):
- **glslang-xenon no 360**: o fork (S31) configurou e compilou com a toolchain do xsdk
  (`libglslang.a`, `libglslang-default-resource-limits.a`); o `port/CMakeLists.txt` o recebe por
  `GLSLANG_XENON_DIR` (`add_subdirectory`) e o liga ao `openrac_renderer_360` quando
  `OPENRAC_VK_GL` está ligado. É o compilador de GLSL do console.
- **O replay com o raster Vulkan**: com `OPENRAC_VK_GL=ON` no build do 360, a biblioteca do
  replay troca `soft_gl.cpp`/`soft_raster.cpp`/`soft_shader.cpp` por `vk_gl.cpp` +
  `vk_gl_shader.cpp`; o `soft_present.cpp` ganhou o desvio por backend (tela, estatísticas do
  raster e VMX só no software) e lê o quadro de volta da GPU (`glReadPixels`) para a cópia ao
  display da CPU. O display segue da plataforma (o `vk_present` fica de fora deste XEX:
  `OPENRAC_GPU_PRESENT=OFF`), então há um dono só do `xsdk_present`.
- **XEX**: `default-vkgl.xex` (27.529.216 bytes) empacotado na pasta do jogo, para o teste no
  console (o `default-gpu.xex` anterior é o do presente na GPU com o raster em software).
- O que falta da fila: compartilhar o dispositivo Vulkan entre `vk_gl` e `vk_present` (o
  `xsdk_gpu_open` declara `assert(!ring)` - dois dispositivos não podem existir) para o quadro
  ficar na GPU de ponta a ponta, sem o readback.

### Console: o XEX do raster Vulkan booota, mas o programa direto não linkava (sessão 92)

O `default-vkgl.xex` rodou no console (`out/work/console-logs/openrac-rac1-pal.log`): sem
crash, filmes e nível 0 carregados (1523 globais), mas o log tinha
`vk gl: no compiler and no SPIR-V registered for this program's GLSL; it draws nothing` e
`replay: direct: the program did not link on the Vulkan backend` - o replay seguia sem
desenhar. A causa: só os testes chamavam `use_glslang()`; no jogo ninguém registrava o
compilador. Correção: o `make_context` do `vk_gl` registra o compilador do build
(`OPENRAC_VK_GL_GLSLANG`) quando nenhum outro foi posto, e configura o cache de shaders da
vulkan4xenon na pasta do jogo (`v4x_set_shader_cache(".")`, no 360).
O XEX reempacotado cresceu para 30.556.160 bytes porque o glslang agora é realmente ligado
(antes o linker o descartava, sem referência). Falta o reteste no console.

O log de 00:35 (sessão 01:25 no relógio do console) ainda mostra o mesmo aviso: era o XEX
anterior. O `vk_gl` passou a registrar uma linha no início do contexto - `vk gl: GLSL compiled
at run time` ou `vk gl: no GLSL compiler, registered SPIR-V only` - para o próximo log dizer
de imediato qual build rodou. O `default.xex` foi reempacotado com ela (30.556.160 bytes).

O log seguinte ainda não tinha a linha do compilador, e a razão é a ordem: o primeiro
`glLinkProgram` acontece antes de qualquer comando Vulkan, então o contexto (e o registro que
eu pus nele) nem existia. O registro do compilador e o cache de shaders da vulkan4xenon
passaram para a primeira chamada de `glLinkProgram` (um `static` que roda uma vez). O
`default.xex` foi reempacotado (30.556.160 bytes, conferido com a string `GLSL compiled at run
time` dentro do XEX). A tela preta do console era o programa direto sem linkar: nada do replay
era desenhado.

### Um dono só da GPU: o vk_present sobre o dispositivo do vk_gl (sessão 92)

O XEX seguinte caiu no launch com `assertion "!ring" failed` em `xsdk_gpu_open`: o display da
plataforma abria a GPU e o vk_gl abria de novo. O xsdk declara um dono só (`assert(!ring)`),
então o `vk_present` deixou de fazer a sua própria instância/dispositivo: ele recebe os
handles do raster (`vk_gl::vulkan`), faz a superfície e a swapchain neles, e amostra
diretamente a imagem do raster (`vk_gl::screen_picture`, com `screen_sample` movendo o layout
antes e depois) - o quadro não volta mais pela CPU nesse caminho. O `vk_gl` passou a habilitar
as extensões de display/swapchain na instância e no dispositivo do console, e o
`OPENRAC_GPU_PRESENT` agora exige o `OPENRAC_VK_GL`. A `Display` da plataforma nunca é aberta
nesse modo. XEX empacotado como `default.xex` (30.580.736 bytes).

### Console: a xost recusa o SPIR-V do par direto - o caminho para o subconjunto (sessão 92)

O XEX com GPU + raster Vulkan mostrou o logo Vulkan e a mesma imagem de antes, travando no
fim (reinício do console). O log (`out/work/console-logs/default.log`) tem o diagnóstico:
`gpu present: 1280x720 through vulkan4xenon, 3 swapchain images`, `vk gl: GLSL compiled at run
time` (o glslang-xenon compilou o GLSL no console) e
`xost failed on SPIR-V AA9F0B5C39A204FE, 1944 bytes, refused: cannot resolve scalar %58`.
- O SPIR-V de 1944 bytes é o **vertex** do par direto, e o `%58` era o load de
  `gl_Position.w` que o meu deslocamento de profundidade fazia: a xost não resolve um load de
  uma saída. Correção no transform: `gl_Position` vira uma local (`openrac_position`), e o
  wrapper escreve `gl_Position` uma vez com o z deslocado.
- Reproduzido no host com a mesma `libxsc` (o `try_xsc` sobre os SPIR-V dumpados por
  `OPENRAC_VK_GL_DUMP`): depois da correção o vertex passa (`ok`, 1 resource, 3 needs) e o
  fragment vai sendo afinado:
  - helpers com mais de um `return` (`sample_scaled_picture`, `alpha_passes`) reescritos com
    saída única (ternários), sem mudar o resultado (o `direct_vk` do PC segue PASS);
  - o próximo limite: `OpImageQuerySizeLod` (`textureSize`) não é suportado pela xost.
- A fila restante: tirar o `textureSize` do shader (um uniforme de tamanho, ou outra expressão),
  seguir a lista da `xsc.md` até o par compilar, e investigar o travamento (o log termina na
  recusa do módulo; o present espera o fence).

Opção 1 do limite do `textureSize` (a que eu tinha proposto antes de desviar): o
`direct.frag` lê o tamanho da textura por um uniforme `tex_T0_size`, que o `direct.cpp`
preenche em `bind_sampled` a partir de `m_sampled_width/height` que o `sampled_texture` guarda
por fonte (snapshot, picture mantida, alvo off-screen, cópia do frame e o pool - cujo
`texture_size` foi acrescentado ao `TexturePool`). Resultado no `xsc` do host: o vertex
continua `ok` e o fragment passou do `textureSize` para o limite estrutural seguinte
(`if/else arm does not assign ...; indexed access into a local or output not supported`) - o
que pede um shader escrito para o subconjunto da Xenos (o caminho do `direct360`), não o par
completo do port. `vk_gl` e `direct_vk` do PC seguem PASS e o build do 360 linka.

### O par de shaders do replay dentro do subconjunto da Xenos (sessão 92)

Sequência para o fragment passar na xost, cada passo medido com o `xsc` do host:
- O `direct360.frag` (nosso fragment do 360) foi reescrito para o subconjunto: sem ternário (o
  glslang transforma um ternário com expressão num braço em if/else, que a xsc recusa ao lado
  do discard), tudo por `mix`/`step`; sem escrita em parte de uma local (valores inteiros);
  helpers com uma saída; o discard como único ramo.
- O `vk_gl` passou a declarar os uniforms `int` como `float` no bloco (a xsc não baixa int de
  bloco) e o `glUniform1i` grava o valor como float.
- O `direct.cpp` usa o `direct360.frag` quando `OPENRAC_VK_GL`; o texto entra pelo
  `renderer_shaders.h` gerado.
- Resultado: vertex `ok (534 words, 1 resources, 3 needs)` e fragment
  `ok (4134 words, 3 resources, 25 needs)` - **o par inteiro passa na xost**. O `direct_vk`
  do PC segue PASS.
- XEX reempacotado: `default.xex` (30.588.928 bytes).

Console 2026-12-20 (novo `default.xex`): o presente assumiu (`gpu present: 1280x720 through
vulkan4xenon, 3 swapchain images`), o glslang-xenon compilou o vertex (1304 us) e o fragment
(666 ms, a primeira compilação), a xost compilou o vertex, e parou em
`not supported: push constants past 128 bytes` (`vkCreatePipelineLayout` -8) - a Xenos aceita
128 bytes de push constants, e o pipeline layout pedia 256. O range passou a ser o tamanho real
dos uniforms do programa (arredondado a 16, com aviso se passar de 128). Com isso o par
inteiro compila na xost do host (vertex `ok`, fragment `ok` 3 recursos 25 needs), `vk_gl` e
`direct_vk` do PC seguem PASS, e o `default.xex` foi reempacotado (30.588.928 bytes).

Console 2026-12-20 (XEX com o par no subconjunto): o par linkou e o presente assumiu, mas a
imagem era uma cor só (rosa na tela; o mapa de cor todo R, checksum constante, 129024 pixels
"lit" em todo frame) - a imagem da tela nunca era escrita. Causa achada na fonte da
vulkan4xenon (`src/queue.c`, `apply_viewport`): com altura de viewport negativa (o meu jeito de
emular o NDC y-up do GL) ela cruza o viewport com o scissor supondo altura positiva e o
scissor sai vazio (`top` 448, `bottom` 0) - nada rasteriza. Correção: o viewport volta a ser
positivo (coordenadas do Vulkan) e a inversão do y foi para o vertex shader, com o front face
invertido em compensação (a inversão troca o winding) e o culling do GL honrado no pipeline.
`vk_gl` e `direct_vk` do PC seguem PASS (o sprite cai no mesmo lugar), e o `default.xex` foi
reempacotado (30.588.928 bytes).

Console 2026-12-20 (com o y corrigido): o replay desenha e o texto sai nítido (o mantenedor
confirma que os problemas de nitidez e de alinhamento de linhas sumiram), mas o 2D saía
ilegível e partes da tela mostravam gradiente roxo/estático. Duas causas achadas:
- **o alpha test estava invertido** no `direct360.frag` (`!=` onde o port usa `==`): os pixels
  que passavam eram descartados;
- **memória da GPU esgotada**: 358 `vkAllocateMemory returned -2`, com
  `MmAllocatePhysicalMemoryEx(524288 bytes) failed` - o readback de 512 KB por frame (e os
  staging de upload) alocava e liberava no heap de 256 MB da vulkan4xenon até falhar; depois
  disso as texturas ficavam sem imagem e o desenho lia lixo. Agora o staging e o readback são
  buffers persistentes do contexto (crescem uma vez).
O mundo 3D não aparece porque o replay 2D não processa a VU1/XGKICK (M11, conhecido). XEX
reempacotado (30.593.024 bytes); a escala/posição do 2D é o que resta conferir.

### O mundo 3D: o que falta (sessão 92)

O mundo 3D não sai hoje no console porque o replay é o intérprete 2D: a geometria do mundo
vem da VU1 pelo XGKICK, que ele não processa (M11). O caminho nativo do mundo é o renderer
da cena (`port/scene`, `LevelScene`), que o harness do PC já desenha pelo soft GL.
Inventário de `openrac::gl` que esse caminho usa (port/scene, renderer/world, effects,
frontend): 70 funções distintas, das quais o `vk_gl` já implementa 68; as duas últimas
(`glDrawElements`, `glDrawElementsInstanced`) foram implementadas agora (draws por índice a
partir do element buffer do VAO). O que falta para o mundo no console: compilar o renderer da
cena no build do 360 (hoje ele só existe no build da janela), ler os dados de nível pela
plataforma, e trazer os shaders da cena (mesh, céu, sombras, paleta) ao subconjunto da xost -
o maior trabalho, como o do par direto.

### O caminho do mundo no 360: a cadeia da cena sai do Window.cmake (sessão 92)

Primeiro passo da fatia (c): `port/cmake/World.cmake` reúne a cadeia do renderer do mundo
(openrac_renderer, openrac_renderer_world, openrac_viewer_third_party, openrac_materials,
openrac_scene, openrac_scene_renderer e o `openrac_embed_shaders`), que vivia só no
`Window.cmake`. Ele é incluído quando há janela (`OPENRAC_PORT_WINDOW`) ou com a opção nova
`OPENRAC_WORLD_360`. Os ajustes para os dois builds conviventes:
- o `openrac_renderer` troca `renderer/gl/gl.cpp` e `shader.cpp` pelo backend do replay também
  com `OPENRAC_VK_GL` (não só `OPENRAC_SOFT_GL`);
- a xxHash do `openrac_renderer` usa o shim quando o build não traz a dependência;
- o `soft_support.cpp` do replay sai quando o renderer completo está presente (símbolos
  duplicados);
- o texto de shaders do replay vai para `generated-replay/`, separado do
  `generated/renderer_shaders.h` do renderer (os dois colidiam no mesmo arquivo quando o
  build tem janela e replay);
- o `openrac_renderer_360_shader_text` só é ligado no build sem janela.
O build do PC com janela linkou de novo (`openrac-rac1-pal`), e o do 360 continua igual com a
opção desligada. O próximo passo é configurar um build do 360 com `OPENRAC_WORLD_360=ON` e
resolver o que faltar (cgltf/stb e o resto da cadeia) para a cena compilar no console.

### O mundo no 360: a cena compila para o console (sessão 92)

Continuando a fatia (c), com o build do 360 em `OPENRAC_WORLD_360=ON`:
- `openrac_viewer_third_party` precisava do cgltf e do stb, que só eram baixados pelas
  dependências da janela: o `World.cmake` os busca quando não há (configurado aqui com
  `FETCHCONTENT_SOURCE_DIR_*` para os clones já baixados).
- O `openrac_renderer` compila `enhanced/renderer/*`, que inclui os headers gerados
  `enhanced_texture_shaders.h` e `enhanced_viewer_shaders.h`: os blocos
  `openrac_enhanced_textures` e `openrac_enhanced_viewer` foram movidos do `Window.cmake` para
  o `World.cmake` também.
- Resultado: **`libopenrac_scene.a` e `libopenrac_scene_renderer.a` compilam para
  `powerpc-xsdk-elf`** no build do 360. O build do PC com janela segue linkando.
- Próximos passos: levar o driver do mundo (o `frontend/world.cpp`, hoje só no build da
  janela) ao 360 sem SDL/imgui, ligá-lo ao `openrac_game_world_view`, e compilar os shaders da
  cena no subconjunto da xost.

### O driver do mundo no 360: o que o build mostrou (sessão 92)

O `frontend/world.cpp` (2979 linhas, o driver do mundo) foi tentado no build do 360 com a
toolchain do console: ele só usa SDL em dois pontos (um include e um `SDL_IsMainThread` dentro
do caminho `OPENRAC_VULKAN`, que o backend do replay não toma) e o overlay de debug em dois
(todos guardados por `__XSDK__` agora). O que trava é a cadeia de includes do frontend da
janela: `frontend.h` → `openrac/game_host.h` → ... → `platform/bindings.h`, que inclui
`SDL3/SDL.h`. Levar o driver ao console é separar o frontend (janela) do mundo, um refactor
próprio; a cena em si (`openrac_scene`, `openrac_scene_renderer`) já compila para o 360.

### O driver do mundo compila para o 360 (sessão 92)

Com um stub do header do SDL para o console (`tools/port-build/src/sdl360/SDL3/SDL.h`: só os
tipos que os headers compartilhados nomeiam - nada no 360 passa pelo SDL) e os guardas de
`__XSDK__` no overlay de debug, o `game/common/frontend/world.cpp` (2979 linhas, o driver do
mundo) compila para `powerpc-xsdk-elf` com `-fsyntax-only`. O que falta para desenhá-lo no
console é a sequência mínima da cena (carregar o nível, `LevelScene::upload`, camadas,
câmera) ligada ao `openrac_game_world_view`.

### A gravação do frame do mundo compila para o 360 (sessão 92)

Com o stub do SDL ampliado (SDL_Window, SDL_Renderer), o `frontend/scene_frame.cpp` (1171
linhas: a montagem do frame do mundo - câmera, buckets, gravação das camadas no renderer da
cena) compila para `powerpc-xsdk-elf`, como o `world.cpp`. Os que ainda faltam no stub são
os do laço da janela e do input (`frame.cpp`, `interpolation.cpp` pedem SDL_GetTicks e
SDL_EVENT_QUIT; `input.cpp` pede a API de gamepad) - não o desenho do mundo, que no console
lê o pad pelo xsdk.

### O mundo no host pelo vk_gl: o driver e o UBO (sessão 92)

- `tools/port-build/src/gl360/world_vk.cpp`: o ponto de entrada do mundo no console - carrega
  o nível exportado (`scene::load_level`), sobe na cena (`LevelScene::upload`), põe uma câmera
  sobre os limites do nível, escolhe a cenografia e desenha as camadas estáticas pelo `vk_gl`,
  lendo o quadro de volta para um PPM. Compila para `powerpc-xsdk-elf`.
- Alvo de host `world_vk_test` (opção `OPENRAC_WORLD_360` + `OPENRAC_VK_GL`): no lavapipe ele
  carrega o nível 99 e chega à compilação dos shaders da cena.
- O `vk_gl` passou dos push constants para um **uniform buffer**: o mesh da cena pede 3136
  bytes de uniforms e a Xenos aceita 128 de push constants. O bloco de valores é único e igual
  nas duas etapas (set 0, binding depois dos samplers), o buffer é host-visible e descrito uma
  vez; `vk_gl` e `direct_vk` do PC seguem PASS.
- Próximo bloqueio: a composição do texto dos shaders da cena (o renderer injeta helpers como o
  `upscaled_texture_colours.glsl`), que o driver ainda passa cru.

### O mundo 3D desenhado pelo vk_gl (sessão 92)

O driver `world_vk` desenhou o nível pelo backend Vulkan no host (lavapipe):
- nível 99: 118294 pixels acesos de 229376;
- nível 0 (Metropolis): 68808 acesos, com as texturas e a geometria do nível visíveis
  (`/tmp/opencode/world00.png`).
A composição que faltava era a da classe Shader: o marcador do `upscaled_texture_colours` é
trocado pelo helper (`shader_sources.h`), como o `shader.cpp` do port faz, e o dump de GLSL
passou a sair também quando a compilação falha. A câmera do driver é uma heurística pelos
limites do nível: a vista correta (a câmera do jogo) é o próximo ajuste.

### Os shaders da cena contra a xost: o inventário (sessão 92)

O dump do `vk_gl` passou a numerar cada programa (o renderer liga vários), e os 10 pares da
corrida do nível 0 foram checados com o `xsc` do host:
- 1 par passa (`ok`);
- 7 vertex shaders recusados por `matrix operand must be a uniform Load` (as matrizes de
  instância/skinning chegam por um load que a xsc não aceita);
- os fragments: helper com mais de um `return` (`platinum_texel`), if/else que não atribui a
  saída, load inteiro não dobrável, `discard` ao lado de outro if/else, e dois casos
  `malformed: list index out of range` (a própria xsc estoura no SPIR-V).
São as mesmas classes que o par direto tinha; cada shader é um caso. O próximo passo é
reescrevê-los para o subconjunto (ou mudar o que o `vk_gl` deixa chegar à xsc), um a um.

### Shaders da cena: skinning e modelo sem operandos de matriz (sessão 92)

Na sequência do inventário, as duas primeiras causas do `matrix operand must be a uniform
Load` no vertex do mesh foram removidas no `mesh.vert`:
- o skinning: em vez de montar a `mat4 skin` (soma de matrizes ponderadas) e multiplicá-la pela
  posição, cada coluna da matriz do joint é aplicada com `dot` (`joint_apply`,
  `joint_apply_normal`), acumulada pelo peso - o mesmo produto, sem matriz como operando;
- o modelo: a `mat4 model` (atributo de 4 locations) virou quatro `vec4` (`model_0..3`, o mesmo
  layout de vértice) com `model_apply`/`model_apply_normal` por `dot`.
O `vk_gl` também deixou de envolver o `main` do shader: o y/z do GL são aplicados logo após
cada escrita de `gl_Position` (um wrapper com return antecipado é recusado pela xsc). A xsc
passou do erro de matriz para `integer Load must be a foldable local` no programa 1 - o
próximo caso da fila. `vk_gl` e `direct_vk` do PC seguem PASS, e o mundo continua desenhando
no host.

Seguindo a fila dos shaders da cena: o `int` de bloco só existe no caminho HLSL da xsc
(`xsc_lower.c`, `int_load`), então o `vk_gl` voltou a declarar os uniforms `int` como `float`
no bloco (com o valor do `glUniform1i` gravado como float). O vertex do programa 1 passou do
erro de int para `OpImageFetch` (`texelFetch` da paleta de joints), que a xsc deste xsdk não
lê - o próximo caso. `vk_gl` e `direct_vk` do PC seguem PASS.

O `texelFetch` saiu do `mesh.vert`: a paleta e a textura de luzes são lidas com `textureLod`
no centro do texel, com os tamanhos em uniforms (`palette_size`, `light_size`) que o
`level_renderer.cpp` põe onde liga as texturas (a paleta é 1024 x `m_palette_rows`, as luzes
1024 x `m_light_texels / 1024`). O `bind_prepass_uniforms` deixou de ser estático para ler os
membros. A xsc então recusou `CompositeConstruct` de inteiros (o `ivec2` da paleta, agora dois
ints), depois `Bitcast` (`int(uvec)` dos joints - virou `int(float(...))`) e agora para em
`OpConvertUToF`, que a xost também não lê. Cada limite é um caso; o do `uvec` dos joints
provavelmente pede o renderer declarar o atributo como float.

O vertex do mesh da cena passou na xsc (`ok`, 3 resources, 28 needs) - o primeiro shader da
cena aceito. No fragment, a reescrita de saída única segue ajudante a ajudante (`platinum_*`,
`obsidian_*` feitos; o próximo é `paint_texel`); uma reescrita automática de 17 casos de uma vez
quebrou o shader e foi revertida - cada caso é conferido pelo desenho no host (68808 pixels no
nível 0, o mesmo antes e depois). Os joints agora chegam como bytes normalizados (o `uvec` não
tem operação que a xost leia).

O fragment do mesh foi avançando no subconjunto da xsc: mais 7 helpers com saída única
(`obsidian_shine`, `energy_colour`, `energy_shine`, `paint_shine`, `retail_ambient_floor`,
`standard_surface`, `probe_surface`) e as condições com `&&`/`||` reescritas como ternários
aninhados (o `&&` de duas comparações vira `OpLogicalNotEqual`, que a xost não lê). O desenho no
host não mudou um pixel (68808 acesos). O próximo limite é outra dessas cadeias booleanas, no
`main`. Regra aprendida: cada caso é reescrito à mão e conferido pelo desenho - a reescrita
automática em lote não é segura.

O caso seguinte era `(c.a >= 1.0) != (opacity_split > 0)`: comparação de dois booleanos, que o
glslang baixa para `OpLogicalNotEqual` (recusado pela xost). Os dois lados viraram floats 0/1
explícitos nos três sítios, e a comparação é a de float comum. Com isso, **8 dos 10 programas
da cena passam inteiros na xsc** (vertex e fragment ok); restam o mesh_depth (programas 9 e 10:
o mesmo skinning antigo no vertex e um `malformed` interno da xsc no fragment). O desenho do
host segue idêntico (68808 pixels no nível 0).

O depth prepass (programas 9 e 10) recebeu o mesmo tratamento do mesh: skinning por colunas
com `dot`, modelo em quatro `vec4`, paleta e luzes por `textureLod` com os tamanhos em
uniformes. Os dois vertex passam na xsc; restam os dois fragments, em que a própria xsc
estoura (`malformed: list index out of range`, de `xsc_compile.c`/`xsc_lower_fragment.c`/
`xsc_resolve.c`) - é um defeito dela com esse SPIR-V, a isolar reduzindo o shader.

Os dois últimos programas da cena (o fragment do depth prepass) foram reduzidos até a causa:
a xsc estoura com **qualquer** fragment sem saída de cor - até um `main` vazio de 45 palavras
dá `malformed: list index out of range`; com uma saída escrita, compila. O `mesh_depth.frag`
variante sem normais passou a escrever um `depth_colour` limpo (o alvo não lê a cor). Com isso
**os 10 pares da cena passam na xsc** (vertex e fragment), e o nível 0 continua desenhando no
host com o mesmo pixel (68808).

O build do 360 com o raster Vulkan voltou a linkar: a classe Shader do replay usava
`shader_sources.cpp` (do renderer da janela), que o jogo do console não liga - a troca do
marcador foi embutida no `vk_gl_shader.cpp` (o sampler simples; sem renderização enhanced no
360). XEX reempacotado: `default.xex` (30.597.120 bytes), com os 10 programas da cena dentro do
subconjunto da xsc e o presente na GPU sobre o dispositivo do raster.

### Console: o presente e o raster Vulkan rodando no jogo (sessão 92)

O XEX com tudo junto foi para o console (`out/work/console-logs/default.log`) e funcionou por
~15 minutos de jogo: `gpu present: 1280x720 through vulkan4xenon, 3 swapchain images`, o
glslang-xenon compilou o par direto no console (2852 e 16612 bytes; a xost aceitou os dois), o
replay desenhou com draws e vértices reais, o nível 0 carregou e o jogo rodou até o frame 8917.
Depois a memória da GPU esgotou (`MmAllocatePhysicalMemoryEx(65536 bytes) failed`,
`vkAllocateMemory returned -2`) e o jogo caiu (fault 0xC0000005 lendo 0x4). Causa provável: a
recriação do framebuffer dos FBOs a cada troca de anexo sem destruir o antigo (e as pipelines
presas a passes recriados). Correção: o framebuffer antigo é destruído antes do novo e o
render pass é mantido (os formatos não mudam), então as pipelines seguem válidas.
`default.xex` reempacotado (30.597.120 bytes). O consumo de memória dos recursos (texturas do
pool, pipelines) segue como o próximo ponto a limitar.

Console 2026-12-20 (XEX sem o readback no presente): o desenho por frame caiu de ~70-85 ms
para 0,5-7,2 ms (25 medições, pior caso 7,2 ms), sem crash e sem falta de memória. O presente
na GPU amostra a imagem do raster direto, então o tick não sincroniza mais com a GPU para
trazer o quadro de volta.

### O mundo 3D no jogo do 360: o gancho e o XEX (sessão 92)

O driver do mundo virou biblioteca (`world_draw.{h,cpp}`: carrega o nível uma vez, desenha as
camadas a cada frame) e o `openrac_game_world_view` o chama no build do 360 com
`OPENRAC_WORLD_360`, com a câmera e a posição do herói que o jogo expõe e o nível carregado
(`openrac_game_loaded_overlay`). O CMake liga `world_draw.cpp` ao `openrac_renderer_360` e a
cadeia da cena ao jogo. O `default.xex` foi reempacotado com o mundo dentro (32.186.368 bytes).
Pelo caminho: o `mesh_depth.frag` sem normais escreve `surface_normal` (o nome que as variantes
do port procuram), e o `hero_fur_debug` é declarado no `mesh.frag` (uma variante o usava sem o
trecho da fur). O build do PC com janela linka com `OPENRAC_VULKAN=OFF` (o pacote de shaders
Vulkan do port tem problemas latentes que o cache escondia; não é o caminho do 360).

Console 2026-12-20 (XEX com o mundo): rodou ~13 mil frames (8 minutos) e o heap da GPU
esgotou de novo, com fault depois. Achei mais um vazamento direto: o `glBufferData` recriava o
buffer sem destruir o antigo, e o renderer chama isso a cada flush. Corrigido (o buffer antigo é
liberado antes do novo), e o `vk_gl` passou a contar os bytes retidos por tipo (texturas,
buffers, host), que o relatório do replay registra a cada 120 frames - o próximo log diz onde
o heap está indo.

Console 2026-12-20 (XEX com o buffer reaproveitado): a memória da GPU ficou plana -
`gpu memory: 4924 KB textures, 66 KB buffers, 256 KB host` repetido por ~16 mil frames, sem
nenhuma falha de alocação e sem crash (o pior frame mediu 13 ms de desenho). O vazamento de
buffers era a causa do esgotamento.
O mundo 3D não apareceu porque o `openrac_game_world_view()` nunca é chamado no R&C1 (só nos
hosts do rac2/rac3): o gancho foi posto no `func_002352C8` do rac1 (TfragProc, o primeiro passe
nativo do mundo depois do céu), que é o ponto de vista do mundo do jogo.

Console 2026-12-20 (XEX com o gancho do mundo no rac1): o gancho rodou no jogo
(`world: cannot read glTF port/pal/level_00/sky.glb`, repetido), mas os arquivos existem no
console (baixados por FTP: manifest.json e sky.glb). A causa é a ordem de bytes: o cgltf lê o
cabeçalho do GLB com memcpy assumindo little-endian, e no PPC o magic/versão saem trocados. O
`open_gltf` do port agora, em host big-endian, lê o arquivo e troca os seis words do cabeçalho
antes do `cgltf_parse`. Falta o mesmo tratamento nos dados dos accessors (`cgltf_accessor_read_*`
também copia componentes little-endian: posições, normais, UVs, joints, pesos e matrizes),
o próximo passo do caminho do mundo no console.

Os accessors do glTF têm a mesma ordem de bytes do cabeçalho: `scene/gltf_read.h` lê um elemento
com as conversões do cgltf, mas com os componentes na ordem do host (no PC ele simplesmente
chama o cgltf). Os 19 usos do `level.cpp` e do `prop_rig.cpp` passaram por ele. O mundo no host
segue idêntico (68808). XEX reempacotado (32.194.560 bytes) e subido ao console por FTP.

### O glTF no console: o GLB desmontado na carga (sessão 92)

O XEX de diagnóstico (com o cabeçalho do GLB trocado e os accessors lidos na ordem do host) foi
ao console. O log mostrou o cabeçalho certo (`46546c67 00000002 0003fdac 00001768`), os blocos
do JSON com os mesmos hashes do arquivo no PC, e o JSON sozinho parseando (`result 0`) em todas
as tentativas - mas o mesmo JSON pelo caminho GLB do cgltf falhava (`invalid_json`, e mais tarde
`invalid_gltf`), de forma não determinística. Ou seja: os bytes chegam certos à memória do
console e o problema é o wrapper GLB do cgltf em host big-endian (ele lê as palavras do
cabeçalho por memcpy e assume little-endian em todo lugar).

A correção: `read_glb_chunks` (scene/gltf_read.h) monta as palavras do cabeçalho byte a byte, na
ordem little-endian do arquivo, e o `open_gltf` desmonta o GLB na carga - o chunk JSON é
parseado como um `.gltf` e o chunk BIN vira o buffer (`cgltf_data.bin`), com os bytes vivos até
o `cgltf_free` pelo `file_release`. Esse caminho passou a ser o único, em qualquer host: o PC
roda exatamente o mesmo código que o console, e o caminho GLB do cgltf deixa de existir no port.

Validação no PC:
- `gltf_read` (novo): o leitor de chunks contra a leitura do próprio cgltf do mesmo GLB
  sintético, e os accessors com a troca de bytes forçada contra o cgltf, bit a bit;
- `gltf_levels` (novo): todos os glTF dos 21 níveis exportados pelo `open_gltf` real, com cada
  accessor lido nas duas ordens - 6042 arquivos, 764.147 accessors, 60.167.915 elementos, zero
  divergências (o teste skipa sem os dados do jogo);
- o `world_vk` no nível 0 desenha o PPM idêntico ao de antes da mudança (68808 acesos).
- o `world_vk` nos 21 níveis exportados: todos desenham (nível 0: 68808 acesos, nível 99:
  118294, nível 1: 126086, ...); só o nível 98 sai todo preto - uma cena pequena (2,2 MB) em que
  a câmera heurística do harness não enquadra nada, e cuja carga de arquivos passa no
  `gltf_levels`.

### A build completa e a suíte do PC (sessão 92)

- `water_host` não linkava: faltava `MATH` (libm) na declaração do teste - o `water.c` do rac1
  chama `fmaxf`/`fminf`. Corrigido em `Window.cmake`; o teste passa.
- O build de janela com `OPENRAC_VK_GL=ON` não é autocontido: o `gl.cpp` sai do
  `openrac_renderer` (o backend Vulkan o substitui no replay) e os testes da janela não ligam
  esse backend, então ~50 alvos ficam sem a tabela `openrac::gl`. A suíte foi rodada com
  `OPENRAC_VK_GL=OFF` (os testes `vk_gl`/`direct_vk` seguem no `port-build-world`, que é o build
  do replay/mundo).
- Suíte completa nessa configuração (385 testes): 369 passam (96%), 47 skip e 16 falhas:
  - as 7 de ambiente já conhecidas (`rac2_save`/`rac3_save` sem os dados, `xcheck_tool`, o
    hostgen de `rac1-ntsc` pelo decomp ausente, `env`, `mod_binding`, `editor_runtime_cutscenes`);
  - os 2 testes de água de GPU que não compilam (`water_gpu`: `wgl::GL_PIXEL_UNPACK_BUFFER`
    não declarado; `water_mesh_gpu`: `vkgl::submission_counters` sem o renderer Vulkan, que
    este build não liga);
  - `water_bake` (o import do Python falha), `pack_pictures` (o rasterizador SVG aceita um SVG
    vazio que o teste espera recusado), `renderer_texture` (segfault), `keyboard_mouse_load`
    (segfault do SDL sem display), os pins `renderer_textures_pin`/`renderer_rest_pin`/`scene_pin`
    (divergência de golden; no `scene_pin` o backtrace mostra o parse do bloco de sombra do moby,
    não o glTF).
Nada disso é regressão desta sessão: o caminho do glTF e do mundo está coberto pelo `gltf_read`,
`gltf_levels` e `world_vk`, todos PASS.

### O glTF no console: os índices da validação (sessão 92)

O XEX com a carga nova foi ao console: o `sky.glb` passou, e o erro mudou para `terrain.glb is
not valid glTF`. É o `cgltf_validate`: ele acha o maior índice lendo os índices como palavras do
host (little-endian no arquivo), o que num host big-endian dá um limite absurdo e reprova o
arquivo. Correção: `swap_mesh_indices` (scene/gltf_read.h) reverte os índices das primitivas no
lugar ao redor da validação (uma vez por accessor, mesmo compartilhado por primitivas) e os
restaura depois; o erro de validação agora traz o código do resultado. O teste `gltf_read`
confere que o swap acontece uma vez por accessor e que duas chamadas restauram os bytes, e o
`gltf_levels` (6042 arquivos, 60.167.915 elementos) e o `world_vk` do nível 0 (PPM idêntico,
68808 acesos) seguem PASS; o build 360 linka.

## 2026-12-22 · Sessão 93 — lane XDK oficial (Wine) para D3D9

### Objetivo
- Aprender como o Omni360 usa o XSDK/XDK oficial no Linux e implementar no projeto um lane para contornar as limitações do xsdk livre (ex.: renderer DirectX).

### O que foi feito
- Inspecionado `/home/gabriel/Documentos/Omni360/` (`COMPILING.md`, `tools/build_linux.py`): o Omni360 **não usa Docker**; compila no Linux rodando os binários do XDK oficial 21256 (`cl.exe`, `link.exe`, `lib.exe`, `imagexex.exe`, `Bundler.exe`) sob **Wine**, replicando a solution VS2010 em Python. Inclui XDK+VS2010+WinSDK 7.0A, força `xbox_intellisense_platform.h`, copia `bin/win32` para um shim e aplica patch nos exports de versão do `mspdbXX.dll` (quirk de RPC/PDB no Wine), exige `ntlm_auth` (winbind). Linka libs reais (`d3d9.lib`, `d3dx9.lib`, `xgraphics.lib`, `xboxkrnl.lib`, ...). Isso dá D3D9/XAudio2/XUI/XNet reais.
- Criado o lane opt-in `tools/xdk-wine/`: `Dockerfile` (ubuntu 22.04 + wine/wine32/wine64 + winbind + python3; `wineboot` no build), `build.py` (modelo do Omni360: resolve XDK/VS/SDK, shim+patch mspdb, compile/link/imagexex via wine), `run.sh` (monta repo + XDK/VS/SDK read-only; monta `/media,/mnt`), `README.md`. Sintaxe validada (`py_compile` + `bash -n`).
- Probe D3D9 mínimo `tools/xdk-wine/samples/d3d9_probe/` (`main.cpp` + `xex.xml`): `Direct3DCreate9` → `CreateDevice` 1280x720 → clear/present azul, log em `game:\d3d9_probe.log`, sai por botão. Primeiro artefato para provar D3D9 real no hardware.
- ADR-014 (`docs/50-decisoes/ADR-014-LANE-XDK-WINE-D3D9.md`): lane XDK+Wine opt-in, XDK fornecido pelo dev (nunca versionado), xsdk/libxenon permanece padrão (evolui ADR-005 de "só referência" para "referência + lane opt-in").
- `docs/20-referencias/SOURCES.md`: registrada a referência local Omni360 (inspeção).

### Descobertas
- O desbloqueio de D3D9 real no Linux não é Docker: é o XDK oficial sob Wine. Docker aqui é só invólucro reprodutível.
- Confirma o precedente já registrado (S14 bt3xbx / ADR-005) com um exemplo local concreto (Omni360) cujo `build_linux.py` é diretamente reaproveitável como modelo.
- MCPs do projeto (`.opencode/opencode.json`: memory, filesystem-proxy, sequential-thinking) verificados: os três iniciam em stdio sem erro reproduzido (`npx`/node ok; `/tmp/opencode/refs` existe). O proxy de filesystem existe para expor `/tmp/opencode/refs` além do workspace (limitação de roots do OpenCode).

### Decisões
- ADR-014: coexistência de lanes — xsdk padrão aberto; XDK+Wine opt-in para APIs XDK reais (D3D9 primeiro).

### Pendências
- P34 (nova): validar o lane no host com um XDK real montado (`./tools/xdk-wine/run.sh --sample d3d9_probe`), rodar `d3d9_probe.xex` no console e confirmar log/clear azul.
- P34b: implementar o backend D3D9 real do renderer do port (`port/renderer/d3d9_xdk/` ou equivalente) compilado por este lane, mapeando o contrato do `renderer/gl`/`vk_gl`.
- P33/P26/P13/P22/P30/P32 seguem (renderer/performance/validação console).

### Continuação (sessão 93, após liberar disco)
- Disco encheu durante `docker build` da imagem XDK (build morto; `docker system prune -af --volumes` liberou ~20 GB).
- Esqueleto do backend DirectX renderer: `tools/port-build/src/gl360/d3d9_gl.{h,cpp}` (GL sobre D3D9/XDK: device/clear/state/texture/buffer/readback; draw/shader mapping TODO) + `test_direct_d3d9.cpp` (smoke clear+readback). Alvo `d3d9_gl_smoke` no `tools/xdk-wine/build.py`. Não compilado (sem XDK montado).
- `d3d9_gl.cpp` evoluído de stub para bring-up do direct renderer: decodificação de atributos de vértice (pos/stq/cor/fog), `glDrawArrays` (TRIANGLELIST) com `DrawPrimitiveUP`, programa HLSL embutido (vs/ps 3.0) compilado em runtime via `D3DXCompileShader` cobrindo o subconjunto do `direct.vert/frag` (cor/textura/modulação/fog/alpha test/source scale básico), mapeamento de uniforms do direct renderer. Ainda falta: `glDrawElements`, variantes completas do `direct.frag` (distance field/sharpen/upscale/composite/material), e validação de compilação com o XDK montado.
- `d3d9_gl.cpp`: `glDrawElements` (indexado, expansão para triangle list), suporte a TRIANGLE_STRIP/FAN, correção do mapeamento de uniforms (slots por loc*4), `fill_vertex` comum. Ainda depende de compilação/validação com XDK real (P34/P34b).
- Validação estrutural (sem XDK): `d3d9_gl.cpp` e `test_direct_d3d9.cpp` compilam como objeto C++ com um mock mínimo de headers D3D9/XTL (`-D_XBOX`), confirmando tipos/assinaturas/ponteiros PFN do `openrac::gl` e namespace. Erros restantes esperados só contra o XDK real (assinatura 360 de `D3DXCompileShader`/Resolve/formatos).
- Docker image `rac360-xdk-wine:latest` construída com sucesso (wine/ntlm_auth/python3 presentes); `build.py` dentro do container falha de forma limpa sem XDK montado ("XDK not found..."). Lane validada de ponta a ponta exceto compilação XDK real.
