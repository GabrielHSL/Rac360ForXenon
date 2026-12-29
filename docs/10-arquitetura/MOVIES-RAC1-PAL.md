# R&C1 PAL — filmes (start/intro) mapeados por referência

Fontes:
- `games/rac1/decomp/include/structs/disc.h` (`DiscTable.start_movies[4]`, `start_movies_alt[4]`)
- `games/rac1/decomp/src/game/system/bmain.c` (`start_level`: `pal_mode != 0 ? disc_table_g.alt[level] : disc_table_g.normal[level]`; chama `play_mpeg_movie(b,a,...)`)
- `games/rac1/decomp/src/overlays/shared/cutscene_and_movie_playback.c` (`prepare_movie_playback(sector,size,language)`)
- `data/discs.toml` (`rac1-pal`, SCES_509.16 v2.00)
- ISO local: `ISO/Ratchet & Clank (Europe) (En,Fr,De,Es,It) (v2.00).iso`

## Seleção
- **PAL (`pal_mode != 0`)**: usa `alt` = `start_movies_alt[4]` (confirmado em `bmain.c:start_level`).
- Não-PAL: usa `normal` = `start_movies[4]`.

## DiscTable (PAL) lida da ISO
Base localizada na ISO em `0x2EDD88` (start_movies[0] = setor 44148, PSS válido).

`start_movies` (normal, offset 0x1A78):
- [0] sector=44148 size=9879556 (PSS)
- [1] sector=0 size=0 (vazio)
- [2] sector=48973 size=50462724 (PSS)
- [3] sector=73614 size=29720580 (PSS)

`start_movies_alt` (alt, offset 0x1A98) — **usado no PAL**:
- [0] sector=88127 size=37552132 (PSS)
- [1] sector=106464 size=20119556 (PSS)
- [2] sector=116289 size=25804804 (PSS)
- [3] sector=128890 size=33161220 (PSS)

## Estado
- PSS extraídos e convertidos localmente para OMV2 (RGB565 reduzido) em `/tmp/opencode/movies/start_movies_*.omv`.
- `xdk_app` (lane D3D9) prioriza `start_movies_alt_*` para PAL.
- Pendente: integrar no fluxo real do port/jogo (não shell), respeitar `start_level`/`play_mpeg_movie`/idioma; portar decoder PSS C++03 para runtime XDK (movie360).
