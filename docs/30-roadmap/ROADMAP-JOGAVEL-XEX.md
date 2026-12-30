# Roadmap — até build jogável `.xex` (R&C1 no Xbox 360)

Meta: gerar um `default.xex` (lane XDK/D3D9, RGH/JTAG) que inicialize no Xbox 360 e permita jogar R&C1 com fluxo real: boot/intro -> menu -> carregar nível -> gameplay básico.

Princípios (do projeto):
- Uma tarefa por vez, com handoff em `docs/40-status/STATUS.md`.
- Sem smoke como meta; smoke só diagnóstico temporário.
- Sem envio de XEX de teste sem pedido explícito.
- Sem redistribuir assets/código proprietário; ISO/arquivos vêm do usuário.
- C++03/VS2010 no lane XDK (XDK 21256 + Wine).

## Definição de "jogável" (critério final)

O marco só conta como concluído quando no console real (RGH/JTAG):
- [ ] `default.xex` inicia sem crash.
- [ ] Intro/boot segue sequência oficial PAL (ou fallback documentado) com áudio.
- [ ] Menu aceita input (START/A/D-Pad) e inicia jogo.
- [ ] Um nível carrega e renderiza (geometria + texturas + céu) com câmera.
- [ ] Herói aparece e responde a controle (movimento mínimo + câmera).
- [ ] HUD básico visível; sem travar por 60s de gameplay.

## Estado atual (base pronta)

- Lane XDK+Wine+D3D9 compila (`openrac_d3d9`).
- Renderer D3D9 implementa subconjunto `openrac::gl` + draw bridge (`gs_state_360`/`xdk_draw_bridge`).
- Loader de nível real (layout do port) + texturas + placements + câmera (`xdk_level_scene`).
- Input XInput, áudio XAudio2, FS/log/time/disc I/O, guest_mem (32-bit BE-safe).
- Intro: seleção PAL confirmada por decomp (`start_level`/DiscTable) = `start_movies_alt_0..3`; playback OMV2 (vídeo+áudio) funciona; PSS demux+ADPCM áudio-only existe (MPEG2 vídeo C++03 pendente).
- Bloqueio estrutural: port completo é C++20; runtime XDK precisa de fatias C++03/compat.

## Marcos

### J0 — Base de runtime XDK estável (concluído/parcial)
**Saída:** build XDK reproduzível e módulos de plataforma prontos.
- [x] D1 plataforma (fs/log/time/input/audio/video).
- [x] D2 base (guest_mem/disc_io/compat).
- [x] D3 renderer bridge D3D9.
- [x] D4 loader/render de nível real.
Critério: `./tools/xdk-wine/run.sh --sample openrac_d3d9` gera XEX.

### J1 — Fluxo de boot oficial (conteúdo real)
**Saída:** boot -> splash -> intro oficial -> title.
- [x] Seleção PAL por decomp/DiscTable (`start_movies_alt`).
- [x] Playback OMV2 (real, convertido do PSS da ISO) com áudio/skip.
- [ ] Empacotamento/caminho de filmes no pacote do jogo (`game:\movies\start_movies_alt_*.omv`) documentado/automatizado.
- [ ] PSS-direct vídeo no XDK (MPEG2 C++03) — desejável, não bloqueador se OMV2 empacotado.
- [ ] Transição de estados alinhada ao fluxo do jogo (`start_level`/title) sem auto-load forçado (ou gate por config).
Critério: no console, sequência PAL toca com som e chega no title por input.

### J2 — Menu/title utilizável (input real)
**Saída:** usuário escolhe iniciar/selecionar nível sem gambiarras.
- [x] Title com seleção de nível + A/START (base).
- [ ] Fluxo "New Game" (nível inicial do jogo) vs "Level Select" (debug/config).
- [ ] Confirmação/voltar, estado persistente de seleção.
- [ ] Remover auto-load por timeout no modo normal (manter só config debug).
- [ ] Tela de loading com progresso/estado claro.
Critério: navegação só por controle, sem timeout obrigatório.

### J3 — Mundo jogável mínimo (um nível)
**Saída:** nível carrega e dá para explorar.
- [ ] Câmera/hero spawn corretos por dados do nível (não só câmera livre debug).
- [ ] Movimentação básica do herói (input -> deslocamento) no eixo do mundo.
- [ ] Colisão mínima (chão/limites) para não atravessar tudo.
- [ ] Draw order/alpha/culling validados em nível real.
- [ ] HUD mínimo (vida/bolts placeholders ou dados reais quando disponíveis).
Critério: 60s andando no nível sem crash/softlock.

### J4 — Pipeline de dados do jogo confiável
**Saída:** dados extraídos da ISO do usuário viram conteúdo carregável pelo XEX.
- [ ] Ferramenta/documentação: ISO -> extração -> layout esperado pelo runtime XDK.
- [ ] Validação de assets necessários (níveis, texturas, filmes, sons).
- [ ] Caminhos/nomes estáveis (`game:\...`) e fallbacks claros.
- [ ] Reprodutibilidade: comando único para preparar pasta do jogo.
Critério: com ISO PAL válida do usuário, pasta do jogo roda no XEX.

### J5 — Gameplay core (R&C1)
**Saída:** loop de jogo real.
- [ ] Tick/update do gameplay (entidades/hero/camera) integrado (fatias C++03 ou bridge).
- [ ] Armas/tiro básico, coleta de bolts, dano/morte simples.
- [ ] Triggers/portas/carregamento de zonas conforme necessário.
- [ ] Áudio SFX/música do jogo (formato suportado no XDK).
- [ ] Save/load básico (HDD/MCU profile-aware) — mínimo.
Critério: completar objetivo simples em um nível (ou loop gameplay equivalente).

### J6 — Compat/qualidade para "jogável"
**Saída:** estabilidade para jogar sessões curtas.
- [ ] Performance aceitável (meta inicial: estável, sem stutter severo; medir FPS).
- [ ] Correções de renderer (Z/alpha/fog/lighting) nos casos visíveis.
- [ ] Tratamento de erros (asset faltando, arquivo inválido, OOM).
- [ ] Logging útil para diagnóstico no console.
- [ ] Checklist de teste no hardware real.
Critério: sessão de 10+ min sem crash.

### J7 — Empacotamento final XEX
**Saída:** entrega reproduzível.
- [ ] `default.xex` gerado pelo lane XDK com versão/config documentada.
- [ ] Estrutura de pasta `game:\` (xex + dados + filmes) documentada.
- [ ] Script de package (sem incluir assets proprietários).
- [ ] Release notes/checklist de validação.
Critério: terceiro com ISO+ambiente consegue montar a pasta e rodar.

## Sequência recomendada (próximas execuções)

1. **J1 fechar**: automatizar preparo de `game:\movies\` (OMV2 dos 4 PSS PAL) + doc. (baixo risco, alto valor)
2. **J2 fechar**: title/menu limpo e sem auto-load forçado por padrão.
3. **J4 iniciar**: pipeline ISO -> pasta `game:\` para XEX (níveis+texturas+movies).
4. **J3 iniciar**: spawn/movimento do herói + câmera jogável em 1 nível.
5. **J5**: gameplay core por fatias.
6. **J6/J7**: estabilidade + packaging.

## Riscos principais

- **C++20 vs VS2010 (D6):** port completo não compila no XDK; mitigação: fatias C++03/bridge e priorizar runtime jogável.
- **MPEG2 PSS-direct:** custo alto; mitigação: OMV2 empacotado (conteúdo real) enquanto isso.
- **Dados/formatos do jogo:** dependem de extração correta da ISO; mitigação: pipeline reproduzível e validação.
- **Performance/memória Xbox 360:** assets grandes (filmes/texturas); mitigação: streaming/chunking/formatos compactos.
- **Gameplay complexo:** R&C1 tem muitos sistemas; mitigação: vertical slice jogável antes de completude.

## Não fazer agora (desvio)

- Não portar MPEG2 no XDK antes de fechar J1/J2/J4/J3 se OMV2 já atende.
- Não investir no lane xsdk/libxenon (legado).
- Não enviar XEX de teste sem marco real pedido.
