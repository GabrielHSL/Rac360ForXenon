# Pendências

Registro de itens abertos com ID estável. Fechar um item = mudar o status e
registrar a evidência (commit, teste, log). Não apagar linhas: itens fechados
ficam com `fechada`.

Formato: `ID | aberta em | área | descrição | status | evidência`

| ID | Aberta em | Área | Descrição | Status | Evidência |
|---|---|---|---|---|---|
| P01 | 2026-12-15 | ambiente | Instalar dependências apt e a toolchain xsdk no Mint 22.2 | fechada | Pacotes presentes; toolchain reconstruída em 2026-12-15 (`~/xsdk-gcc`, GCC 15.3.0), `make` do xsdk exit 0 e `xsdk_test.xex` com header XEX2 |
| P02 | 2026-12-15 | ingestão | Obter a ISO PAL v2.00 e descartar a USA em `ISO/` | fechada | ISO PAL em `ISO/`, sha256 `0f18a6…`; USA removida |
| P03 | 2026-12-15 | matching | Confirmar serial e versão da ISO pelo `SYSTEM.CNF` | fechada | `SCES_509.16`, VER 2.00, VMODE PAL, volume RATCHETANDCLANK |
| P04 | 2026-12-15 | decomp | ~91 funções não casadas no NTSC-U (só relevante se a USA voltar ao escopo) | aberta | `progress/us/report.json` do `rac1-decomp` |
| P05 | 2026-12-15 | renderização | Escolher caminho B (renderer de alto nível) ou C (replay do GS) no spike M10 | aberta | ADR-007 |
| P06 | 2026-12-15 | referências | Restaurar clones locais quando `/tmp` for limpo | aberta | `tools/fetch-references.sh` |
| P07 | 2026-12-15 | ingestão | Implementar o parser do TOC do R&C (LBA 1500) para listar/extrair níveis e assets | fechada (listagem) | `tools/rac_toc.py`: 1.581 refs globais, 19/19 níveis |
| P08 | 2026-12-15 | ingestão | Extração crua do conteúdo do TOC (~3 GB) para `out/` | fechada | `tools/extract_toc.py`: 833 referências, 3.391.631.648 bytes, sha256 no manifesto (`out/extract/rac1-pal/toc/manifest.json`) |
| P09 | 2026-12-15 | build | `tools/elf2xex.py` é citado no plano e no ADR-005, mas não existe em `tools/` do projeto; a cópia está no clone do xsdk | aberta | usado `out/work/xsdk/tools/elf2xex.py`: XEX2 de 15,5 MB em `out/work/xex/openrac-rac1-pal.xex` (header `XEX2`) |
| P10 | 2026-12-15 | ambiente | Árvore de build antiga da toolchain movida para `~/xsdk-gcc-work/build.pre-20261215` (~5,5 GB) | aberta (pode ser apagada pelo usuário) | Sessão 15 |
| P11 | 2026-12-15 | plataforma | Testar `platform_title.xex` no console RGH/JTAG ou no Xenia | fechada | 2ª execução no console: 60 frames mostrados, hardware thread 0, tom tocado, `exit: status 0` (log em `out/work/console-logs/`) |
| P12 | 2026-12-15 | build | Alvo futuro (M14/M20): empacotar a saída como pasta de jogo no padrão de jogo extraído do 360 — `default.xex` na raiz + assets, a partir de um comando único ISO → pasta | aberta (alvo registrado) | ROADMAP M14/M20; PIPELINE [D]; a pasta de dados do port (`iso_data/rac1` + `sectors.tsv` via `tools/extractor.py`) pede ~5 GB livres e o host tem 6,9 GB com o ISO de 4,2 GB: bloqueada por espaço |
| P13 | 2026-12-15 | endianness | Critério de saída do M8 ("build PPC carrega um nível sem corrupção") e os conversores por formato (M8.2) | em andamento (modelo A implementado; validação pendente) | ADR-011: helpers no gerado, 1.254 `GREF` do C à mão, escalares e records da camada de assets; console roda o jogo sem fault e carrega o level program; falta validar um nível sem corrupção (depende do renderer) e os 3 pontos de `openrac_guest_base` direto |
| P14 | 2026-12-15 | float | Confirmar o comportamento do FPU do EE: denormais, NaN e sinal, arredondamento de div/sqrt. O modelo do port (`common/ps2_float.h`, ReRAC) trunca e zera denormais; o nosso (`rac::platform::ps2float`) arredonda para o par mais próximo e os mantém — medido em 2026-12-15: divergem em ties, underflow e denormais | aberta | comparação em `platform/include/rac/platform/ps2float.h`; o jogo usa o modelo do port |
| P15 | 2026-12-15 | ingestão | Dar tamanho às 5.972 referências do TOC que só têm LBA (músicas, áudio de cena, grupos `lba`) | aberta | `extract_toc.py` as lista como puladas no manifesto |
| P16 | 2026-12-15 | formatos | Tipar os arquivos expandidos dos WAD: 346 `2FIP` convertidos para PNG; 133 desconhecidos (sem magic, ~115 MB) restam | em andamento | `tools/pif.py`; inventário em `out/toc/wad-survey.json` |
| P17 | 2026-12-15 | arquitetura | Encaixe do backend 360 no port importado | fechada | ADR-009: backend implementa a interface `openrac::platform` |
| P18 | 2026-12-15 | renderer | Avaliar no spike do M10 se o port pode desenhar pelo caminho Vulkan/vkgl sobre o vulkan4xenon em vez de um backend Xenos próprio | aberta | ADR-007; vulkan4xenon é um subconjunto de Vulkan 1.0 sobre a camada GPU do xsdk (README do xsdk) |
| P19 | 2026-12-15 | runtime | Fork 32-bit do runtime do port: custo do `G()` checado | fechada (medido) | console: 14/14 PASS; com fast path inline, `G()` RAM ~7,0 ns vs ~1,9 ns direto e ~46 ns na última janela (2^20 leituras) |
| P20 | 2026-12-15 | runtime | Levar o programa do jogo ao link no 360: fechar as lacunas de host do newlib (rusage.ru_maxrss em `common/process.cpp`, CLOCK_THREAD_CPUTIME_ID em `common/slow_cpu.cpp`, e as seguintes) via shim ou patch de fonte | fechada | `openrac-rac1-pal` linka para `powerpc-xsdk-elf` (ELF32 PowerPC big-endian, 30,7 MB) em `/tmp/opencode/port-build-360b`; mudanças do port em `tools/port-build/patches/0003-xsdk-host-gaps.patch` |
| P21 | 2026-12-15 | runtime | Aritmética e ABI de 128 bits no 360: a representação provisória (ADR-010) só copia e zera; implementar helpers (shift/or/soma) se o VU0/MMI gerado precisar, e validar um valor de 128 bits no console | aberta | ADR-010; `port/runtime/include/openrac/guest.h` |
| P22 | 2026-12-16 | runtime | Primeiro boot do port no 360: rodar o XEX no console com a pasta de dados e capturar o `default.log` | em andamento (o jogo roda e desenha o frame; falta o renderer do jogo e entrada) | boot: display 720p OK, 0 erros de leitura de disco, level program carregado, sem crash; `sound: no bank at sector 14527`; logs em `out/work/console-logs/` |
| P23 | 2026-12-16 | plataforma | Backend de plataforma do 360: implementar `openrac::platform` (window, pump, clock, audio, pad, input) sobre `rac::platform`/xsdk (ADR-009) | em andamento | input, display (validado no console: 720p escalado, sem crash) e áudio ligados; leitura de arquivos >2 GB por calls do kernel; falta a janela do frontend (`g_window`), dependente do renderer (M10) |
| P24 | 2026-12-16 | runtime | Testes do caminho de 32 bits no host (`OPENRAC_32BIT=ON`): `runtime`, `expanded_memory` e `ee_ops` passam; `guest_split` falha (SEGV no modo traced) e `memory_elf` espera falhas do modelo plano de 64 bits (filhos sem descritor/espaço) | aberta | `/tmp/opencode/port-build-32` |
| P25 | 2026-12-16 | endianness | M8.2: inventário de acessos (GREF por tipo, campos via G, memcpy cru, base direta, visões duplas) e decisão do modelo - A: memória LE + swap por acesso, ou B: memória BE + conversão na ingestão - num ADR | aberta | `docs/10-arquitetura/ENDIANNESS-M8.md` |
