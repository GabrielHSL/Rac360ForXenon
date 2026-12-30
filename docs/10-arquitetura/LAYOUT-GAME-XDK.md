# Layout da pasta do jogo (XDK/D3D9)

Layout esperado pelo runtime XDK (`openrac_d3d9` / `xdk_level_scene` + `xdk_app`).

Raiz: `game:\` (ou diretório equivalente no PC).

## Estrutura

```text
game:\
  default.xex
  movies\
    start_movies_alt_0.omv
    start_movies_alt_1.omv
    start_movies_alt_2.omv
    start_movies_alt_3.omv
  rac1\
    pal\                       (ou ntsc, conforme dados)
      level_00\
        terrain.glb
        sky.glb
        tfrags\*.glb
        ties\*.glb
        ties.json              (placements; opcional)
        shrubs\*.glb
        shrubs.json
        mobys\*.glb
        mobys.json
      level_01\
        ...
```

## Notas

- Filmes: nomes PAL confirmados por decomp/DiscTable (`start_movies_alt`).
  Gerar com `python3 tools/prepare_xdk_movies.py --iso <ISO_PAL> --out out/game/movies`.
- OMV2 é o formato suportado no runtime atual (vídeo RGB565 + áudio PCM). PSS-direct é pendente.
- O layout de níveis deve seguir o layout exportado pelo port (GLB/JSON por classe).
- Assets/dados do jogo vêm da ISO do usuário; não versionar.
