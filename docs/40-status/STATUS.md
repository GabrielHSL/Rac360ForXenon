# Status do desenvolvimento

Atualizado em: **2026-12-19**

## Handoff (retomar daqui)

- **Última sessão:** 2026-12-27 · Sessão 94 (XDK smoke compila com XDK real): `d3d9_probe.xex`
  recompilado com XDK real e `d3d9_gl_smoke.xex` compilado/linkado/imagexex pelo lane
  `tools/xdk-wine/` (XDK 21256 + VS2010 + WinSDK 7.0A montados em
  `/media/gabriel/626ACFAE6ACF7CF3/Program Files (x86)`).
- **Estado:** lane XDK+Wine funcional para compilar com o XDK oficial (Docker+Wine, cl.exe/link.exe/imagexex).
  Artefatos: `build-xdk-wine/d3d9_probe/d3d9_probe.xex` e `build-xdk-wine/d3d9_gl_smoke/d3d9_gl_smoke.xex`
  (cópia em `/tmp/opencode/d3d9_gl_smoke.xex`). O backend `tools/port-build/src/gl360/d3d9_gl.{h,cpp}`
  foi adaptado para compilar no XDK (VS2010/C++03) e expõe os PFNs de `openrac::gl` usados pelo renderer direto.
  **Não validado no console nesta sessão.** Limitação conhecida: `glReadPixels` do backend D3D9 é stub
  (retorna zeros; readback real no Xenos/TILED pendente), então o smoke atual não confirma pixel vermelho.
- **Próximo passo exato:**
  1. **P34 (validação console):** copiar `build-xdk-wine/d3d9_probe/d3d9_probe.xex` e/ou
     `build-xdk-wine/d3d9_gl_smoke/d3d9_gl_smoke.xex` ao console e coletar log (`game:\d3d9_probe.log` /
     `game:\d3d9_gl_smoke.log`) + resultado visual.
  2. **P34b (D3D9 real):** implementar readback D3D9 real (Resolve/tile) e ampliar o backend para o subset
     usado pelo renderer do jogo; depois plugar como caminho de renderer no build XDK.
  3. **Mundo no console (xsdk):** rodar o XEX atual e puxar `default.log` por FTP
     (`xboxftp:xboxftp@192.168.1.9`, `Hdd1/Jogos/OpenRAC - Ratchet & Clank (PAL)/default.log`) para confirmar
     o carregamento do mundo glTF após o fix de índices.
  4. Simbolizar faults com
     `~/xsdk-gcc/bin/powerpc-xsdk-elf-addr2line -f -C -e /tmp/opencode/port-build-360b/openrac-rac1-pal 0x....`.
- **Bloqueio:** readback D3D9 real (Xenos tiled/Resolve) pendente para smoke visual completo; P13/P21 semânticos.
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
