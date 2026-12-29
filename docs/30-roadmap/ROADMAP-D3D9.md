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
- [ ] Alocador/arena para guest RAM (32MB) + janelas/espelhos (modelo A, BE swap por acesso).
- [ ] Substituir dependências POSIX (`sys/mman`, sinais, backtrace, memfd/shm) por implementações XDK/PC.
- [ ] File IO do guest (iso/disc paths) mapeado para FS XDK.
- [ ] `__int128`/builtins: usar fallback C++03 já existente onde necessário.
Saída: `runtime/memory` + deps mínimas compilam/linkam no VS2010.

## D3 — Renderer D3D9 completo para o port
Meta: `openrac::gl` + GS/draw state suficientes para o renderer do jogo.
- [ ] Completar `d3d9_gl`: blend eq/separate completo, depth/stencil/scissor/cull, viewport, texture formats/wrap/filter, framebuffer/RT mínimo (se exigido), uniforms arrays/matrices, draw arrays/indexed, readback.
- [ ] Portar fatias C++03 do estado GS/direct (`draw_state`, blend/alpha/z/tex env) para `gs_state_360`/equivalente.
- [ ] Traduzir shaders necessários (HLSL fixo por programa/uber-shader C++03) ou gerar variantes compatíveis.
- [ ] Ponte C++03 para substituir uso direto de `direct.cpp` C++20-heavy no build XDK.
Saída: renderer do port compila no XDK e desenha cenas reais.

## D4 — Cena/nível/assets no XDK
Meta: carregar dados do jogo no formato do port.
- [ ] Loader de nível/glTF/material/placements usando FS XDK.
- [ ] Bounds/câmera/instâncias (ties/shrubs/mobys/tfrags) compatíveis com `scene` do port.
- [ ] Cache de texturas/meshes e limites de memória 360.
Saída: cena de nível real renderiza pelo caminho do port.

## D5 — Fluxo do jogo (boot/intro/videos/menu/gameplay)
Meta: fluxo oficial do jogo.
- [ ] Boot/title state machine do jogo (não UI paralela).
- [ ] Movies PSS/intro com áudio (XAudio2) e skip por input.
- [ ] Menu/input/save bindings.
- [ ] Game loop/tick/update/draw integrados.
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
**D2.1 — Runtime/memória guest XDK (32-bit, sem mmap/POSIX)**
- Levantar deps POSIX do `port/runtime/memory.cpp`/`guest.cpp` (mmap/mprotect/sigaction/backtrace/memfd).
- Implementar backend XDK C/C++03 para reserva/alocação da guest RAM (32MB) em `tools/port-build/src/gl360/xdk_guest_mem.{h,cpp}` (VirtualAlloc/XPhysicalAlloc ou malloc alinhado no XDK; fallback host para compilar).
- Definir API mínima: reserve/commit/release/read/write/swap helpers (modelo A BE swap por acesso).
- Integrar no build XDK e compilar.
- Ao concluir: marcar D2.1, atualizar STATUS e seguir para D2.2 (file IO guest/disc paths + runtime deps).
