# Status do desenvolvimento

Atualizado em: **2026-12-19**

## Handoff (retomar daqui)

- **Última sessão:** 2026-12-28 · Sessão 95 (autônoma 8h): P34b + mundo xsdk. Commits: `194d07a`..`3da451b` (ver `git log --oneline`).
  Handoff hora 2: xsdk XEX rebuildado 2x (GL state baseline + fallback de paths); `d3d9_gl_worldframe.xex` e `d3d9_gl_level00.xex` compilados (terrain+ties+shrubs, loader C++03 BE-safe, CreateFileA). Watcher FTP background ativo para upload automático quando console voltar.
- **Estado:** worktree `port/` **alinhado** com `HEAD + 0001 + 0002 + 0003` (verificado aplicando patches em HEAD limpo e diffando; só `__pycache__` difere). XDK lane validada no console: probe/smoke/red/tex/mesh/scene PASS. `gs_state_360` (C++03, blend/alpha/depth/scissor/tex) compila no XDK. Smoke `d3d9_gl_levelmesh` (geometria real de shrubs `level_00` embutida) **desenhou no console** (visual confirmado; v2 log `nonbg=5/5 PASS`); `d3d9_gl_levelmany` (13 meshes) compila/enviado mas ainda FAIL por posicionamento (`nonbg=0/5`) — pipeline D3D9/GL ok, layout do conjunto a ajustar.
  xsdk 360 rebuildado em `/tmp/opencode/port-build-360b` com fix glTF big-endian + logging `world_draw` + baseline GL state: XEX `/tmp/opencode/default-glfix-20261228.xex` (`0x4F520001`). **Novo (D3D9/world real):** `gltf_load_360` (C++03, cgltf, GLB LE manual + swap índices BE) carrega `terrain.glb` level_00 no PC (24300 verts/73560 idx). Smokes XDK compilados: `d3d9_gl_worldframe.xex` (carrega terrain/shrub do `game:`) e `d3d9_gl_level00.xex` (terrain+ties+shrubs). Upload pendente (console FTP fora da rota; watcher em background tenta reenviar).
- **Próximo passo exato:**
  1. **Mundo no console (xsdk, foco principal):** enviar `/tmp/opencode/default-glfix-20261228.xex` para `Hdd1/Jogos/OpenRAC - Ratchet & Clank (PAL)/default.xex` (FTP `xboxftp:xboxftp@192.168.1.9`) e rodar; puxar o log gerado para confirmar load do glTF/nível.
  2. **P34b (integração):** usar `xdk_scene_draw` + `gs_state_360` para montar um smoke XDK que desenhe um subconjunto maior de nível (posicionamento/câmera corretos) como ponte para o renderer real.
  3. **P34b (renderer real):** portar fatia de draw/estado do direct renderer para C++03 (sem STL C++20/`renderer/math.h` C++20) ou criar camada de compat C++03 maior; `direct.cpp` inteiro não compila no VS2010.
  4. Simbolizar faults com
     `~/xsdk-gcc/bin/powerpc-xsdk-elf-addr2line -f -C -e /tmp/opencode/port-build-360b/openrac-rac1-pal 0x....`.
- **Bloqueio:** console FTP inacessível (watcher background ativo tentando upload a cada 60s). Quando console voltar: XEX xsdk pronto em `/tmp/opencode/default-glfix-20261228.xex` e smokes D3D9 em `build-xdk-wine/`. `direct.cpp` C++20-heavy para VS2010 (integração híbrida necessária); P13/P21 semânticos.
- **Ambiente:** Linux Mint 22.2 (Ubuntu 24.04), `remux-server`, 4 núcleos, Docker/Wine presentes.
  Toolchain xsdk em `~/xsdk-gcc` (GCC 15.3.0); árvore do xsdk em
  `out/work/xsdk`; clone do xsdk em `/tmp/opencode/refs/xsdk`; decomp em
  `/tmp/opencode/refs/rac1-decomp`, ligada por symlink em `games/rac1/decomp` e
  `games/rac1/ntsc-decomp` (ignorados pelo git). Dados do port para o harness do M11 em
  `out/work/game-packages/OpenRAC - Ratchet & Clank (PAL)/port/pal` (21 níveis, ~807 MB,
  exportados da ISO do usuário; não versionados).
- **Builds:** PC em `/tmp/opencode/port-build`; 360 em
  `/tmp/opencode/port-build-360b`; harness do replay em `/tmp/opencode/port-build-soft`;
  harness do M11 em `/tmp/opencode/port-build-front-soft` (efêmeros: reconfigurar com
  `cmake -S port -B <dir> -G Ninja -DCMAKE_BUILD_TYPE=Release`; no 360 acrescentar
  `-DCMAKE_TOOLCHAIN_FILE=$PWD/out/work/xsdk/cmake/xsdk.cmake
  -DXSDK_TOOLCHAIN=$HOME/xsdk-gcc -DOPENRAC_PORT_WINDOW=OFF
  -DOPENRAC_ENHANCED_RENDERING=OFF -DOPENRAC_32BIT=ON
  "-DCMAKE_C_FLAGS=-I$PWD/tools/port-build/shim -include limits.h"
  "-DCMAKE_CXX_FLAGS=-I$PWD/tools/port-build/shim -include climits"`;
  no harness do replay: `-DOPENRAC_PORT_WINDOW=OFF -DOPENRAC_SOFT_REPLAY=ON
  -DOPENRAC_ENHANCED_RENDERING=OFF`; no harness do M11: `-DOPENRAC_PORT_WINDOW=ON
  -DOPENRAC_SOFT_GL=ON -DOPENRAC_ENHANCED_RENDERING=OFF -DOPENRAC_VULKAN=OFF`;
  os `-include` cobrem headers que a newlib do 360 não puxa sozinha).
  no 360 `libvulkan4xenon.a` em `out/work/vulkan4xenon/xsdk`; shader pack do replay em
  `out/work/replay-shaders/vk360.spv.bin` + `vk360.meta.h` (gerado por
  `out/work/glslang-xenon/install-xenon/bin/xsc` de `tools/port-build/src/shaders/*vk360*`).
  Lane XDK oficial (opt-in): `tools/xdk-wine/` (Docker+Wine) — saída em `build-xdk-wine/`.
- **Referências:** `/tmp/opencode/refs` (restaurar com `tools/fetch-references.sh`);
  referência local Omni360 em `/home/gabriel/Documentos/Omni360/`.
- **Patches aplicados em `port/` agora (reverter quando não precisar):**
  `tools/port-build/patches/0001-skip-parity-with-one-decomp.patch`,
  `0002-allow-32bit-build.patch` e `0003-xsdk-host-gaps.patch`
  (`patch -R -p1 < ...`).
- **Referências:** clones em `/tmp/opencode/refs` (efêmeros): os do projeto e, para o caminho GPU,
  `vulkan4xenon` (`077b5e2`) e `glslang-xenon` (`d2f0018`), agora também no
  `tools/fetch-references.sh`.

## Resumo

O port do R&C1 roda no console RGH/JTAG pelo XEX do xsdk: o replay em software
desenha o 2D, toca os filmes e lê o pad; o runtime de 32 bits, o disco e o áudio
estão ligados. Os conversores de endianness por formato (M8.2) estão completos;
falta validar um nível no console. O M11 (mundo) está em andamento: no PC, o
harness do frontend sobre o soft GL desenha a cena do título e o soft GL já tem
o stencil e os programas das sombras; no console, o fundo 3D dos menus é o que
falta. As decisões vão do ADR-001 ao ADR-012.

## Marcos

| Marco | Status |
|---|---|
| M0 · Estrutura documental, referências e ambiente | Concluído |
| M1 · Fontes do jogo consolidadas | Concluído |
| M2 · Arquitetura aprovada | Concluído |
| M3 · Ingestão de ISO | Concluído (`tools/ingest_iso.py`) |
| M4 · Matching ISO ↔ decomp ↔ assets | Concluído (`data/discs.toml` + `tools/match_disc.py`) |
| M5 · Extração de assets e overlays | Em andamento (TOC mapeado e extraído cru; falta tipar os formatos) |
| M6 · Build de validação da decomp | Concluído (imagem idêntica ao retail) |
| M7 · Contrato de plataforma e runtime 360 | Concluído (contrato + PC/360 + teste no console) |
| M8 · Endianness e conversores | Em andamento (M8.1 e M8.2 implementados: memória do guest e conversores por formato; falta validar um nível no console, P13) |
| M9 · Float do PS2 | Em andamento (camada `ps2float` com testes x86; modelos documentados em `FLOAT-PS2.md`, comportamento do EE TBD; uso no port pendente) |
| M10 · Spike de renderização | Em andamento (caminho C escolhido; replay em software integrado ao build 360, filmes no display, sonda Xenos provada, presente na GPU pela vulkan4xenon validado no console) |
| M11 · Renderer do mundo | Em andamento (caminho fixado no ADR-012; dados de nível exportados e validados; harness `OPENRAC_SOFT_GL` montado; shaders da cena no soft GL são o que falta, P26) |
| M12–M20 | Não iniciados |

## Decisões aprovadas

- **ADR-001:** alvo `.xex` em console RGH/JTAG.
- **ADR-002:** referências somente-leitura + `SOURCES.md`.
- **ADR-003:** trilha de preparação (substituído pelo ADR-004).
- **ADR-004:** OpenRAC como upstream do jogo + trilha híbrida.
- **ADR-005:** saída por xsdk + `elf2xex.py` (XEX2 não assinado).
- **ADR-006:** modelo big-endian explícito.
- **ADR-007:** spike de renderização antes de escolher B ou C.
- **ADR-008:** licença do produto GPL-3.0.
- **ADR-009:** backend 360 implementa a interface `openrac::platform` do port.
- **ADR-010:** inteiro de 128 bits no 360: escalar opaco de 16 bytes (provisório).
- **ADR-011:** endianness modelo A (memória LE + swap por acesso).
- **ADR-012:** o M11 segue o renderer da cena do jogo (`LevelScene`), exercitado pelo harness sobre o soft GL.

## Escopo

- **Agora:** Ratchet & Clank 1 (PS2).
- **Depois:** R&C2 e R&C3 com o mesmo pipeline.

## Próximos passos

1. M7: contrato de plataforma (vídeo, áudio, input, filesystem, memória) e
   runtime 360 sobre o xsdk.
2. M5: extração crua do TOC quando o port precisar dos assets (P08).
3. P05: spike de renderização para escolher o caminho B ou C (ADR-007).
