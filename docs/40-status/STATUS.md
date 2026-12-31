# Status do desenvolvimento

Atualizado em: **2026-12-19**

## Handoff (retomar daqui)

- **Direção (2026-12-29):** migração completa para **D3D9/XDK** (lane XDK+Wine, C++03). xsdk/libxenon legado. Sem smokes como meta; sem envio para console/teste até atingir critério real de boot.
- **Roadmap técnico:** `docs/30-roadmap/ROADMAP-D3D9.md`.
- **Roadmap de produto (XEX jogável):** `docs/30-roadmap/ROADMAP-JOGAVEL-XEX.md`.
- **Última tarefa concluída:** boot XDK/D3D9 entra direto nos filmes reais de abertura PAL (`start_movies_alt_0..3.omv`); playback de filme mais seguro (áudio em chunks, sem recriar VBO por frame); menu limpo sem branding de debug. XEX buildado; deploy FTP tentado (console offline no momento).
- **Pacote console (Hdd1):** `/Hdd1/Jogos/OpenRAC - Ratchet & Clank (PAL)/` com `default.xex`, `movies/start_movies_alt_0..3.omv`, `rac1/pal/level_00/`.
- **Bloqueio principal (pedido do usuário):** título/menu ORIGINAL do R&C1 vem da lógica/runtime do jogo (não do shell/host frontend). `port/` é C++20; XDK é C++03/VS2010. Estratégia aprovada: portar/integrar fatia mínima do runtime do jogo (C do decomp + adapters C++03) para XDK+D3D9.
- **Próxima tarefa exata (Fase D/E):** confirmar formato PAL completo do `all_text` (base/idioma/seção) e remover fallback fixo dos 3 IDs; detalhar conteúdo real dos params `D_001D5008/D_001D4F80/D_001D4B08` (subpáginas/slots/options completas) para substituir stubs. Critério “teste no console” segue pendente até validar menu/fluxo completo no build real.

## Progresso por marco (%)

| Marco | % | Estado |
|---|---:|---|
| M0 Estrutura/referências/ambiente | 100% | Concluído |
| M1 Fontes do jogo consolidadas | 100% | Concluído |
| M2 Arquitetura aprovada | 100% | Concluído |
| M3 Ingestão de ISO | 100% | Concluído |
| M4 Matching ISO↔decomp↔assets | 100% | Concluído |
| M5 Extração de assets/overlays | 60% | TOC bruto extraído; falta tipagem completa |
| M6 Build de validação da decomp | 100% | Concluído |
| M7 Contrato de plataforma/runtime 360 | 100% | Concluído |
| M8 Endianness/conversores | 70% | M8.1/M8.2 feitos; falta validação nível no console |
| M9 Float PS2 | 40% | camada `ps2float` + testes; uso no port pendente |
| M10 Spike de renderização | 100% | Concluído (XDK+D3D9 é caminho ativo) |
| M11 Renderer do mundo | 45% | scene/loader XDK parcial; falta integração completa/runtime real |
| M12-M20 | 0% | Não iniciados |
| J0 Bootstrap XDK | 100% | Concluído |
| J1 Intro/vídeos reais | 60% | OMV2 PAL real toca no XDK; PSS-direct/MPEG2 XDK pendente |
| J2 Menu/input | 35% | Menu placeholder funcional; menu original do jogo pendente |
| J3 Mundo/level_00 | 35% | Loader manifest+render existe; falta fluxo real/spawn/gameplay |
| J4 Pipeline de dados | 45% | `prepare_xdk_*` + layout; falta automação completa/mais níveis |
| J5 Gameplay mínimo | 5% | Somente câmera livre |
| J6 Runtime original do jogo (boot/title/menu) | 97% | Fase A-D: bridge decomp + stubs hw + tick caminho decomp + menu draw guiado por estado decomp (layout main menu R&C: New/Load/Options) + textura UI real extraída + fundo 3D real. Pendente: páginas/assets/menu UI original completa e execução real de handlers/draw do jogo. |
| J7 Conteúdo completo | 0% | Não iniciado |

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
