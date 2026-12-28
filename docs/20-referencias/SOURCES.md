# Fontes de referência (SOURCES)

Cópias somente leitura em `references/` (fora do versionamento). As cópias locais
usadas nesta sessão de pesquisa ficaram em `/tmp/opencode/refs/` e não fazem parte
do repositório.

| ID | Fonte | URL | Commit / data | Licença | Abrangência | Papel |
|---|---|---|---|---|---|---|
| S01 | Free60Project/libxenon | https://github.com/Free60Project/libxenon | `6be28d9` · 2026-12-01 | BSD-3-Clause | Xbox 360 | SDK bare-metal, drivers de hardware, toolchain devkitxenon, ELF p/ Xell |
| S02 | Wolf3s/SDLx360 | https://github.com/Wolf3s/SDLx360 | `5846d46` · 2026-08-29 | LGPL-2.1 | Xbox 360 | SDL 1.2 sobre XDK: D3D9, XAudio2, XInput, threads |
| S03 | LibXenonProject/libSDLXenon | https://github.com/LibXenonProject/libSDLXenon | `61c35d3` · 2012-07-28 | LGPL-2.1 | Xbox 360 | SDL 1.2 sobre libxenon (video/audio/joystick/thread xenon) |
| S04 | XenonLibrary wiki | https://xenonlibrary.com/wiki/Main_Page | sem commit (wiki) · consultado 2026-12-15 | conteúdo do site | Xbox 360 | Referência de hardware: placas, bootloaders 1BL–7BL, post codes, erros |
| S05 | fabegalo/ps2-native — `docs/ARCHITECTURE.md` | https://github.com/fabegalo/ps2-native/blob/main/docs/ARCHITECTURE.md | HEAD `4f0866e` · consultado 2026-12-15 | a confirmar | PS2 / Recompilação | Arquitetura AOT EE/IOP/VU, runtime HLE, estado único do console, decisões |
| S06 | fabegalo/ps2-native — `docs/LAUNCHER.md` | https://github.com/fabegalo/ps2-native/blob/main/docs/LAUNCHER.md | HEAD `4f0866e` · consultado 2026-12-15 | a confirmar | PS2 | Launcher Qt, identificação de ISO/BIOS/NVM, persistência, fluxo Importar→Preparar→Jogar |
| S07 | openpak/x360-sdk | https://github.com/openpak/x360-sdk | `b7a3f35` · 2026-11-07 | MIT | Xbox 360 | Fork do xsdk mantido pela OpenPak |
| S08 | xenosworks/xsdk | https://github.com/xenosworks/xsdk | `9e6de98` · 2026-11-16 | MIT | Xbox 360 | SDK homebrew completo: toolchain GCC 15 PPC, XEX2, kernel/XAM, GPU Xenos, áudio |
| S09 | rexglue/rexglue-sdk | https://github.com/rexglue/rexglue-sdk | HEAD `0a5135f` · consultado 2026-12-15 | Other (termos a confirmar) | Recompilação | Recompilação estática XEX PowerPC → C++ (direção inversa), runtime HLE baseado no Xenia |
| S10 | OpenRAC/OpenRAC | https://github.com/OpenRAC/OpenRAC | `0b33c8e` · 2026-12-15 | por diretório (decomp GPL-3.0; extrator MIT) | Jogo / PS2 | Decompilação C do Ratchet & Clank + port nativo para PC (Windows, macOS, Linux, Android; pasta iOS), launcher, extrator, SDK de mods |
| S11 | ran-j/PS2Recomp | https://github.com/ran-j/PS2Recomp | `a25c97a` · 2026-12-11 | GPL-3.0 | Recompilação | Recompilador estático MIPS R5900 → C++ com runtime EE/IOP/VU0, stubs, fluxo Ghidra |
| S12 | cualquiercosa327/psretrox | https://github.com/cualquiercosa327/psretrox | `a7bd938` · 2024-11-29 | CC BY-NC-SA 4.0 | PS2 | Protótipo de decompilação/recompilação e extrator de assets (VAG, modelos 3D, .MB/.MH/.BD/.BH/.PSS) |
| S13 | exoteric33/ps2-native-recomp | https://github.com/exoteric33/ps2-native-recomp | `be84718` · 2026-12-14 | MIT | PS2 / Recompilação | Recompilador EE → C++ + runtime que emula GS/VU/IOP/IPU (WebGPU); AOT com tradução em runtime e cache |
| S14 | Lucas-Tito/bt3xbx | https://github.com/Lucas-Tito/bt3xbx | `17bdd9c` · 2026-11-29 | AGPL-3.0 (1.2.0+); MIT até 1.1.0 | Jogo / Xbox 360 | Port do BT3 (PS2) para `.xex` em RGH/JTAG via XDK; correções big-endian, gravação GS/VU1, guia em pt-BR |
| S15 | Guia técnico de portabilidade PS2 → Xbox 360 | cópia local `references/diferencas_arquitetura_ps2_xbox360.txt` (não versionada) | 2026-12-15 | documento do projeto | PS2 / Xbox 360 | Comparativo de hardware, 7 pontos críticos, SDKs e fontes de documentação |
| S16 | Horrible-Dev/OXDK | https://github.com/Horrible-Dev/OXDK | consultado 2026-12-15 | Other | Xbox 360 | Cross-compilação de projetos do XDK em macOS/Linux com clang + LLVM patchado (ABI Xenon); exige o XDK do usuário |
| S17 | PSI-Rockin/ps2tek | https://github.com/PSI-Rockin/ps2tek | consultado 2026-12-15 | documentação | PS2 | Referência de hardware PS2: EE, VU, GS, SPU2, IOP, mapas de memória e I/O |
| S18 | xenia-project/xenia | https://github.com/xenia-project/xenia | consultado 2026-12-15 (não clonado) | a confirmar | Xbox 360 | Emulador de referência: kernel, XAM, Xenos, formato XEX |
| S19 | PCSX2/pcsx2 | https://github.com/PCSX2/pcsx2 | consultado 2026-12-15 (não clonado) | a confirmar | PS2 | Emulador de referência: EE, VU0/VU1, GS, SPU2, IOP |
| S20 | OpenXeChain | https://github.com/OpenXeChain | consultado 2026-12-15 | Other | Xbox 360 | Toolchain LLVM para 360 e SynthXEX (construtor de XEX2) |
| S21 | landaire/xenon-forge | https://github.com/landaire/xenon-forge | consultado 2026-12-15 | Apache-2.0 | Xbox 360 | Toolchain open-source para desenvolvimento no 360 |
| S22 | landaire/openxbdm | https://github.com/landaire/openxbdm | consultado 2026-12-15 | a confirmar | Xbox 360 | Implementação aberta do XBDM (debug monitor) |
| S23 | OpenRAC/rac1-decomp | https://github.com/OpenRAC/rac1-decomp | `f911d6e` · 2026-11-08 | GPL-3.0 | Jogo / PS2 | Matching decompilação de R&C1 (PAL v2.00 primária; v1.00, JP; NTSC-U via Lombyte) |
| S24 | OpenRAC/rac2-decomp | https://github.com/OpenRAC/rac2-decomp | `c1fb081` · 2026-11-27 | GPL-3.0 | Jogo / PS2 | Matching decompilação de Going Commando (USA v1.01 primária; 27 fases + boot; PAL/JP/KR/US2 no mesmo C) |
| S25 | OpenRAC/rac3-decomp | https://git.openrac.dev/OpenRAC/rac3-decomp | `d1b8273` · 2026-12-14 | GPL-3.0 | Jogo / PS2 | Matching decompilação de Up Your Arsenal (PAL v1.00 primária; NTSC-U compartilha o C; 3 programas + 49 fases) |
| S26 | xenosworks/vulkan4xenon | https://github.com/xenosworks/vulkan4xenon | `077b5e2` · 2026-12-04 | MIT | Xbox 360 | Subconjunto de Vulkan 1.0 sobre a camada GPU do xsdk; o Dusklight desenha por ele. `libvulkan4xenon.a` e o `vulkan4xenon_test.xex` (523 checagens) construídos contra o xsdk do projeto em 2026-12-19 |
| S27 | xenosworks/SDL-xenon | https://github.com/xenosworks/SDL-xenon | consultado 2026-12-15 (não clonado) | a confirmar | Xbox 360 | SDL 3 portado para o xsdk |
| S28 | xenosworks/FAudio-xenon | https://github.com/xenosworks/FAudio-xenon | consultado 2026-12-15 (não clonado) | a confirmar | Xbox 360 | A API do XAudio2 pelo FAudio, no xsdk |
| S29 | xenosworks/dusklight-xenon | https://github.com/xenosworks/dusklight-xenon | consultado 2026-12-15 (não clonado) | a confirmar | Xbox 360 | Precedente de um port de jogo rodando no 360 via vulkan4xenon |
| S30 | xenosworks/aurora-xenon | https://github.com/xenosworks/aurora-xenon | consultado 2026-12-15 (não clonado) | MIT | Xbox 360 | Aurora (camada GameCube/Wii do encounter) com backend vulkan4xenon |
| S31 | xenosworks/glslang-xenon | https://github.com/xenosworks/glslang-xenon | `d2f0018` · 2026-10-21 | a confirmar | Xbox 360 | glslang (GLSL → SPIR-V) para o xsdk; a vulkan4xenon compila os shaders do 360 a partir do SPIR-V |

## Observações

- **S09** é a direção inversa da nossa (360 → PC), mas documenta codegen PowerPC,
  formato XEX e o contrato de runtime HLE (kernel/XAM/Xenos) de um título do 360.
- **S05/S06** citam o projeto `x360-native` e o ReXGlue como modelo do mesmo desenho
  no lado Xbox 360; vale trazer `x360-native` como fonte quando disponível.
- A organização `xsdk-project` no GitHub **não** é relacionada a Xbox 360 (é o xSDK
  de HPC científico); a fonte correta é `xenosworks/xsdk` (S08).
- Licenças: BSD-3 (S01), LGPL-2.1 (S02, S03), MIT (S07, S08), a confirmar (S05, S06, S09).

## Recebidas em 2026-12-15

- S10 OpenRAC (decompilação e port do R&C).
- S11 PS2Recomp (recompilador MIPS → C++).
- S12 psretrox (protótipo e extrator).
- S13 ps2-native-recomp (recompilador EE + runtime).
- S14 bt3xbx (port PS2 → Xbox 360).

Análise detalhada: `ANALISE-2026-12-15.md`.

## Pendentes de recebimento

- `x360-native` (citado por S05/S06; opcional).

## Port vendorizado

- **S10 (OpenRAC)**: o port foi importado para `port/` (commit `0b33c8e`, 2026-12-15),
  sem assets do jogo: só código (GPL-3.0-or-later, `port/README.md`). Para atualizar,
  copiar de novo do clone pinado em `references/OpenRAC/port`. Nosso trabalho fica
  em `platform/` e `tools/`, não em `port/`.

## Recebidas em 2026-12-22

- **Omni360** (referência local, inspecionada; não vendorizada): `/home/gabriel/Documentos/Omni360/` (repo local). Dashboard/homebrew Xbox 360 (XDK). Relevância: prova o build Linux do XDK oficial sob Wine (`tools/build_linux.py`: `cl/link/lib/imagexex/Bundler` via Wine, shim mspdb, `ntlm_auth`/winbind; linka `d3d9.lib`/xgraphics/XAudio2 reais) — modelo direto para o lane `tools/xdk-wine/`. Licença: ver repo original; não copiar código proprietário do XDK.
