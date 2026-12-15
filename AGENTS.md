# AGENTS.md — Rac360ForXenon

## Objetivo

Pesquisar, documentar e construir um pipeline que recebe uma ISO de PlayStation 2
(trilogia Ratchet & Clank) e produz uma pasta de jogo compilada em `.xex` para
Xbox 360 (consoles RGH/JTAG).

## Idioma e estilo

- Documentação em português (pt-BR).
- Código, identificadores, nomes de arquivos de código e mensagens de erro em inglês.
- Host de desenvolvimento: **Linux Mint** (ver `docs/10-arquitetura/AMBIENTE-LINUX-MINT.md`).
- Fatos de plataforma sempre citam a fonte (ver `docs/20-referencias/SOURCES.md`).
- O que ainda não foi comprovado é marcado como **TBD**; nunca é apresentado como fato.

## Estrutura do repositório

```
AGENTS.md
docs/
  00-visao/          visão, escopo, não-escopo, glossário
  10-arquitetura/    pipeline, plataforma, riscos
  20-referencias/    SOURCES.md (índice das fontes externas)
  30-roadmap/        ROADMAP.md (marcos M0..Mn)
  40-status/         STATUS.md, DEVLOG.md, PENDENCIAS.md, TEMPLATE-SESSAO.md
  50-decisoes/       ADRs (decisões arquiteturais)
references/          cópias somente-leitura das fontes (gitignored, exceto o README)
port/                port do jogo do OpenRAC, vendorizado (código upstream, GPL-3.0)
platform/            contrato de plataforma `rac::platform` (PC para testes + backend 360)
tools/               scripts do projeto (ex.: fetch-references.sh)
```

## Regras

1. **Nunca redistribuir assets, dados ou código do jogo.** O repositório contém
   ferramentas, código próprio e documentação. A ISO e os arquivos extraídos são
   sempre do usuário.2. `references/` é somente leitura: cópias das fontes externas com origem, commit
   e licença registrados em `SOURCES.md`. Nada é editado ali.
3. Toda fonte nova entra em `SOURCES.md` com URL, commit, data, licença e
   abrangência (Xbox 360 / PS2 / Recompilação / Jogo).
4. Toda decisão arquitetural relevante vira um ADR em `docs/50-decisoes/`.
5. Marcos de roadmap têm ID `MNN` e critério de saída explícito.
6. Ao final de cada sessão, seguir `docs/40-status/TEMPLATE-SESSAO.md`: atualizar
   `STATUS.md` (incluindo o bloco Handoff), `DEVLOG.md`, `PENDENCIAS.md` e, se
   houver decisão nova, um ADR.
7. O alvo é console **RGH/JTAG**. Não há suporte a console retail assinado.
8. Licenças de terceiros são respeitadas; código copiado mantém aviso e créditos.

## Fluxo de trabalho

- Camada de entrada: ISO PS2 → identificação → extração (ELF EE, IRX, assets, microcódigo VU).
- Camada de preparação: análise e recompilação (EE/IOP/VU) ou reaproveitamento de decomp do jogo.
- Camada de port: contrato de plataforma (vídeo, áudio, input, filesystem, memória).
- Camada de saída: compilação PowerPC (xsdk) → empacotamento XEX2 → boot no console.

## Estado

Projeto em fase de pesquisa e arquitetura. Ver `docs/40-status/STATUS.md`.
