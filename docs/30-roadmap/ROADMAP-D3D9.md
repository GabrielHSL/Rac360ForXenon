# Roadmap D3D9/XDK (migração completa)

Objetivo: concluir o port do OpenRAC para Xbox 360 no lane **XDK+Wine+D3D9** (C++03/VS2010), tornando-o o caminho principal, e descontinuar a dependência do lane xsdk/libxenon no fluxo do produto.

Princípios:
- Sem smokes como meta; smokes só como diagnóstico temporário quando inevitável.
- Uma tarefa por vez; ao concluir, atualizar handoff para a próxima.
- Sem envio para console/teste até haver marcos reais completos.
- Código/identificadores em inglês; docs pt-BR; nada proprietário versionado.

## D0 — Baseline (feito/parcial)
- [x] Lane XDK+Wine build funcionando (`tools/xdk-wine/`).
- [x] `d3d9_gl` implementa subconjunto de `openrac::gl` (clear/state/tex/buf/draw/uniform/matrix).
- [x] Loader GLB C++03 (`gltf_load_360`) + leitura BE-safe.
- [x] `gs_state_360` (blend/alpha/depth/scissor/texture) inicial.
- [x] Módulos runtime XDK iniciais: `xdk_time/input/audio/font/file/texture/placements`.
- [ ] Remover caminho paralelo "xdk_app viewer" como produto; reaproveitar só módulos.

## D1 — Plataforma XDK (contrato do port)
Meta: implementar no XDK os serviços que o port espera (fs/log/time/input/pad/audio/display/pump/paths).
- [x] `xdk_fs` (D1.1): read_all/exists/list_files/join/normalize (`game:\`/`hdd:\`) + loaders migrados.
- [x] `xdk_log` (D1.1): DebugOutput + arquivo log.
- [x] D1.2 `xdk_time/xdk_input` consolidados como módulos de plataforma (API estável).
- [x] D1.2 `xdk_audio`: XAudio2 PCM16 com cópia interna + purge de buffers (lifetime seguro).
- [x] D1.2 `xdk_video`: adapter init/present/size sobre `d3d9_gl`.
- [x] D1.3 Adapter base XDK: `xdk_platform` facade + `xdk_audio_bridge` (`openrac_xsdk_audio_*`) + `xdk_file_io` (`openrac_file_*`) + mapeamento (`docs/10-arquitetura/PLATAFORMA-XDK-D3D9.md`).
Saída: port compila unidades de plataforma XDK sem SDL/xsdk. (núcleo C++20 do port ainda bloqueado para VS2010 — D6)

## D2 — Runtime/guest XDK (32-bit)
Meta: runtime do port rodando no XDK sem POSIX/mmap.
- [x] D2.1 `xdk_guest_mem` (C++03): janelas 32-bit, alloc/free RAM, load/store BE-safe (modelo A). Compila XDK/host.
- [x] D2.2 `xdk_disc_io` (C/C++03): resolve paths lógicos para `game:\`, wrappers openrac_file_* (offset 64-bit). Compila XDK.
- [x] D2.3 Inventário POSIX + shim mínimo: `docs/10-arquitetura/RUNTIME-XDK-POSIX.md`, `xdk_posix_shim.h`. (guardas no `port/` pendentes, exigem sincronizar patch 0003 com cuidado pois `port/` está dirty).
- [x] D2.4 Compat MSVC/XDK: `xdk_compat.h` (bswap/isinf fallbacks). `guest.h` já tem fallback `__int128` mas depende de `__builtin_bswap*` (pendente guarda MSVC no port quando entrar em D6).
Saída: base de compat pronta; runtime completo no VS2010 segue bloqueado por C++20/POSIX (tratado em D6).

## D3 — Renderer D3D9 completo para o port
Meta: `openrac::gl` + GS/draw state suficientes para o renderer do jogo.
- [x] D3.1 Cobertura de símbolos `openrac::gl` no `d3d9_gl` (31 faltantes adicionados: stencil real D3D9, TexParameterf, GetStringi, instanced fallback, info logs, stubs seguros). Compila XDK.
- [x] D3.2 Semântica GL crítica (parcial): blend eq/separate real, stencil enable/op básico, cull básico, enable/disable stencil. Compila XDK.
- [x] D3.3 `gs_state_360` expandido para `DrawState360` C++03 (blend/alpha/depth/scissor/color mask/texture/fog) + helpers GS. Compila XDK.
- [x] D3.4 Shader base D3D9: contrato mapeado + `direct360.hlsl` referência alinhado ao `d3d9_gl` (fallback inline permanece).
- [x] D3.5 `xdk_draw_bridge` (C++03) criado: aplica `DrawState360` + draw indexed por `openrac::gl` (sem `direct.cpp`). Compila XDK.
Saída: renderer do port compila no XDK e desenha cenas reais.

## D4 — Cena/nível/assets no XDK
Meta: carregar dados do jogo no formato do port.
- [x] D4.1 `xdk_level_scene` (C++03): loader/render de nível pelo layout do port (`terrain/sky/tfrags/ties/shrubs/mobys`) com `gltf_load_360`+`xdk_draw_bridge`+`gs_state_360`+texturas. Compila XDK.
- [x] D4.2 Cache simples de textura por path (`xdk_texture`) + limites configuráveis no loader (`LoadLimits`). Compila XDK.
- [x] D4.3 Instâncias/placements/câmera (base): placements por classe (`xdk_placements`) para ties/shrubs/mobys + `Camera`/MVP no `xdk_level_scene`. Compila XDK.
Saída: cena de nível real renderiza pelo caminho do port.

## D5 — Fluxo do jogo (boot/intro/videos/menu/gameplay)
Meta: fluxo oficial do jogo.
- [ ] D5.1 Boot/intro/movie/title flow (base XDK): splash->intro(movie OMV1 se existir)->title->load->ingame; skip por input; XAudio2. (base existe em `xdk_app`, falta conteúdo oficial/fluxo do port)
- [ ] D5.2 Menu/input/save bindings reais.
- [ ] D5.3 Game loop/tick/update/draw integrados ao port.
Saída: boot -> intro/video -> menu -> gameplay world.

## D6 — Build XDK do port completo
Meta: compilar o port/jogo no XDK como alvo principal.
- [ ] `tools/xdk-wine/build.py` (ou driver dedicado) compila unidades do port em C++03/compat.
- [ ] Compat headers C++03 para STL/constructs usados no port (mínimo necessário).
- [ ] Remover dependência de SDL/xsdk no alvo XDK.
- [ ] Gerar `default.xex` (XDK lane) como artefato principal.
Saída: build único D3D9/XDK.

## D7 — Descomissionar xsdk/libxenon
Meta: xsdk vira legado.
- [ ] Documentar lane xsdk como legado/remoção.
- [ ] Remover refs de build padrão para xsdk (manter histórico/refs).
- [ ] Limpar código específico xsdk não mais usado no caminho principal.
Saída: caminho padrão = D3D9/XDK.

## Próxima tarefa (handoff)
**D5.1b — Movie PSS real no XDK (decoder) + conversão**
- ISO PAL encontrada: `ISO/Ratchet & Clank (Europe) (En,Fr,De,Es,It) (v2.00).iso`.
- PSS extraídos (LSNs 44148,580721,591666,612235) validados com `tools/pss_to_omv` (movie0: 363 frames 512x416 25fps + áudio).
- OMV1 raw é inviável (muito grande). Próximo: portar decoder PSS/MPEG2 (`port/media`) para C++03 no XDK (`tools/port-build/src/gl360/movie360/`, shim `movie360_compat.h` iniciado).
- Adaptar `xdk_movie` para decodificar PSS (ou formato compacto) no runtime XDK.
- Compilar alvo XDK.
- Ao concluir: marcar D5.1, atualizar STATUS e seguir para D5.2 (menu/input/save).
