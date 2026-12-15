# ADR-003 · Trilha de preparação: AOT binária × port por código-fonte

- **Status:** Substituído por ADR-004 (2026-12-15)
- **Data:** 2026-12-15

## Contexto

Há duas formas de chegar ao código do jogo em PowerPC:

1. **AOT binária**: recompilar estaticamente a ELF/IRX/VU da ISO (modelo
   `ps2-native`/PS2Recomp): MIPS EE/IOP/VU → C++, com runtime HLE. Genérico, parte
   direto da ISO, mas exige cobrir todo o código usado pelo jogo.
2. **Port por código-fonte**: usar a decompilação C/C++ do Ratchet & Clank como
   lógica e casar com os assets da ISO da versão correspondente, como fazem os ports
   para Windows/Linux/iOS. Menos trabalho de tradução de CPU, mas depende da
   completude da decomp e do matching de versão da ISO.

## Proposta

Arquitetura híbrida, a confirmar após os repositórios:

- Front-end genérico (ingestão da ISO, identificação, catálogo de assets) sempre.
- Lógica do jogo pela decompilação, quando a versão da ISO casar com a decomp.
- AOT binária como caminho alternativo/fallback para partes não decompiladas
  (overlays, IRX, microcódigo VU), dentro da mesma arquitetura de runtime.

## Consequências (se aceito)

- O pipeline final não é "puro" binário nem "puro" fonte; é um híbrido com
  contratos explícitos entre as camadas.
- Requer matching rigoroso ISO ↔ decomp (serial, região, versão).
- A camada de plataforma (GS/Xenos, SPU2, input, memória) é comum às duas trilhas.

## Alternativas consideradas

- Só AOT binária: mais genérica, porém muito mais cara.
- Só port por fonte: mais rápido, porém depende da decomp e ignora a ISO como entrada
  além dos assets.
