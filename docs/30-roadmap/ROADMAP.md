# Roadmap

Marcos com ID `MNN`. Cada um tem objetivo e critério de saída verificável.
O status vive em `docs/40-status/STATUS.md`.

## Fase 0 · Fundação

### M0 · Estrutura documental, referências e ambiente
- Objetivo: repositório com AGENTS.md, visão, arquitetura, referências indexadas e ambiente de build documentado.
- Saída: `SOURCES.md` com todos os pins; `AMBIENTE-LINUX-MINT.md`; DEVLOG e STATUS em dia.

### M1 · Fontes do jogo consolidadas
- Objetivo: decomps (R&C1–3) e ports isolados, mapeados e cruzados com a base do 360.
- Saída: análise das decomps; mapa de módulos (boot + overlays); ports de referência mapeados.

### M2 · Arquitetura aprovada
- Objetivo: revisar e aceitar ADR-004 a ADR-008.
- Saída: ADRs aceitos; `PIPELINE.md` e roadmap congelados para a fase 1.

## Fase 1 · Ingestão e matching

### M3 · Ingestão de ISO
- Objetivo: identificar `SYSTEM.CNF`/`BOOT2`, serial, região, versão e hash de uma ISO.
- Saída: comando que gera um manifesto de identidade a partir da ISO.

### M4 · Matching ISO ↔ decomp ↔ assets
- Objetivo: casar a ISO com a versão da decomp e o catálogo de assets.
- Saída: tabela de compatibilidade por versão; recusa explícita quando não casar.

### M5 · Extração de assets e overlays
- Objetivo: extrair boot ELF, overlays de fase e assets para uma árvore de trabalho.
- Saída: árvore reproduzível por hash, sem modificar a ISO.

## Fase 2 · Preparação do código

### M6 · Build de validação da decomp
- Objetivo: compilar a decomp com a toolchain original e reproduzir o executável PS2 byte a byte.
- Saída: hash igual ao retail; regressão automatizada no contêiner.

### M7 · Contrato de plataforma e runtime 360
- Objetivo: definir a API portátil (memória, threads, I/O, tempo, vídeo, áudio, input) e o runtime do xsdk.
- Saída: cabeçalhos + implementação PC (teste) + implementação 360 mínima.

### M8 · Endianness e conversores
- Objetivo: implementar o modelo big-endian do ADR-006 e os conversores por formato.
- Saída: build PPC carrega um nível sem corrupção; testes x86 × PPC.

### M9 · Float do PS2
- Objetivo: camada `ps2float` e uso onde a fidelidade exigir.
- Saída: testes diferenciais contra a referência.

## Fase 3 · Plataforma 360

### M10 · Spike de renderização
- Objetivo: comparar os caminhos B (renderer de alto nível) e C (gravação/replay do GS) do ADR-007.
- Saída: relatório com fps, fidelidade e esforço; decisão registrada.

### M11 · Renderer jogável
- Objetivo: implementar o caminho escolhido GS → Xenos o suficiente para o jogo.
- Saída: menus e primeira fase desenhados corretamente.

### M12 · Áudio
- Objetivo: SPU2 → PCM → áudio do xsdk, com sincronização.
- Saída: música e efeitos audíveis no console.

### M13 · Input, save e filesystem
- Objetivo: pad, memory card e CDVD mapeados para XInput/arquivos.
- Saída: controlar o jogo e salvar/carregar.

### M14 · Build PPC + XEX2 + boot
- Objetivo: pipeline de compilação e empacotamento de ponta a ponta.
- Saída: `default.xex` inicia no console RGH.

## Fase 4 · Jogo

### M15 · R&C1: boot e menu
- Saída: logos e menu navegável no 360.

### M16 · R&C1: gameplay
- Saída: primeira fase jogável.

### M17 · Desempenho
- Saída: metas de fps definidas e atingidas.

### M18 · R&C2
- Saída: Going Commando pelo mesmo pipeline.

### M19 · R&C3
- Saída: Up Your Arsenal pelo mesmo pipeline.

### M20 · Empacotamento final
- Saída: comando único ISO → pasta de jogo + `.xex`.
