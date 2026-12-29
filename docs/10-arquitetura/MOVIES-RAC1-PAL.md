# R&C1 PAL — filmes (start/intro) mapeados por referência

Fontes:
- `games/rac1/decomp/include/structs/disc.h` (`DiscTable.start_movies[4]`, `start_movies_alt[4]`; "played by start_level" / "while D_0015ED80 is set")
- `games/rac1/decomp/src/overlays/shared/cutscene_and_movie_playback.c` (`PlayMovieEntryIfIdle`, `queue_movie_with_game_language`, `prepare_movie_playback(sector,size,language)`)
- `data/discs.toml` (`rac1-pal`, SCES_509.16 v2.00)
- ISO local do projeto: `ISO/Ratchet & Clank (Europe) (En,Fr,De,Es,It) (v2.00).iso`

## Leitura da DiscTable (PAL) da ISO
Base localizada na ISO em `0x2EDD88` (hipótese validada: `start_movies[0]` aponta para setor 44148, PSS válido).

`start_movies[4]` (offset 0x1A78):
- [0] sector=44148 size=9879556 (`000001ba` PSS)
- [1] sector=0 size=0 (vazio)
- [2] sector=48973 size=50462724 (`000001ba` PSS)
- [3] sector=73614 size=29720580 (`000001ba` PSS)

`start_movies_alt[4]` (offset 0x1A98):
- [0] sector=88127 size=37552132
- [1] sector=106464 size=20119556
- [2] sector=116289 size=25804804
- [3] sector=128890 size=33161220

## Estado
- PSS extraídos e convertidos localmente para OMV2 (RGB565 reduzido) em `/tmp/opencode/movies/start_movies_*.omv`.
- `xdk_app` (lane D3D9) procura esses nomes em `game:\movies\`.
- Pendente: confirmar ordem exata de seleção PAL (`D_0015ED80`/start_level) e reproduzir sequência oficial no fluxo do jogo.
