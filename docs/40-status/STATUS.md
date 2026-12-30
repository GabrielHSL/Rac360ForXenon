# Status do desenvolvimento

Atualizado em: **2026-12-19**

## Handoff (retomar daqui)

- **Direção (2026-12-29):** migração completa para **D3D9/XDK** (lane XDK+Wine, C++03). xsdk/libxenon passa a legado a ser descontinuado. Sem smokes como meta; sem envio para console/teste; desenvolvimento contínuo por tarefas.
- **Roadmap ativo (técnico):** `docs/30-roadmap/ROADMAP-D3D9.md`.
- **Roadmap de produto (até XEX jogável):** `docs/30-roadmap/ROADMAP-JOGAVEL-XEX.md`.
- **Última tarefa concluída:** J4a/J3-prep — loader manifesto OpenRAC no XDK + `xdk_app` usa esse caminho (default `game:\rac1\pal`, level_00). Build XDK OK.
- **XEX completo para 1º teste no console (pacote local montado):** `out/game/default.xex` + `out/game/movies/start_movies_alt_0..3.omv` + `out/game/rac1/pal/level_00/` (não versionado). Fluxo esperado: splash→intro PAL (skip A/START/B)→title (A/START carrega)→level_00.
- **Ressalvas conhecidas:** gameplay/herói completo não implementado (câmera livre); validação real depende do console; outros níveis não empacotados.
- **Próxima tarefa exata (D5.1b continuação — decoder PSS no XDK):**
  1. Terminar adaptação C++03/VS2010 de `movie360/*` (vlc/mpeg2/movie restantes: optional/span/unique_ptr/shared_ptr/auto/range-for/array).
  2. Integrar decoder ao `xdk_movie` (abrir PSS real) e compilar no XDK.
  3. Ajustar intro para tocar PSS/filmes oficiais em ordem com XAudio2+skip.
  4. Compilar alvo XDK.
  5. Ao concluir: marcar D5.1, atualizar STATUS e seguir para **D5.2 (menu/input/save)**.
- **Regra de continuidade:** ao terminar cada tarefa, atualizar roadmap + STATUS com a próxima tarefa exata e seguir sem aguardar aprovação.
- **Estado técnico:** `d3d9_gl`/loaders/runtime modules XDK compilam; port completo ainda não compila no VS2010 (C++20). `xdk_app` é harness legado (não produto).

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
