# Pipeline de arquitetura

## Visão geral

```
ISO PS2 ──► [A] Ingestão ──► [B] Análise/Preparação ──► [C] Camada de jogo/port ──► [D] Build 360 ──► game.xex
             (ELF, IRX,         (descobrir código,         (contrato de plataforma:    (PowerPC/xsdk,
              assets, VU)        recompilar ou usar         vídeo, áudio, input,        XEX2, RGH)
                                 decomp existente)          memória, filesystem)
```

Cada estágio é independente e testável. A ISO de entrada é sempre do usuário; o
repositório não carrega conteúdo do jogo.

## [A] Ingestão

Entrada: ISO 9660 (2048 bytes/setor) ou imagem raw (2352, Mode 1/Mode 2 Form 1).

**Layout do R&C (descoberto em 2026-12-15):** o ISO 9660 do disco contém apenas
`SYSTEM.CNF`, o ELF de boot e `IOPRP243.IMG`; o restante do conteúdo está num TOC
próprio do jogo (tabela de níveis e grupos de assets, com cabeçalho no LBA 1500),
lido pelo extrator do OpenRAC (S10). A ingestão precisa tratar os dois níveis.

Responsabilidades:
- Parse de `SYSTEM.CNF` (`BOOT2`), serial e região.
- Extração do ELF principal da EE, dos módulos IRX referenciados e dos assets.
- Descoberta de microcódigo VU (inclusive uploads VIF `MPG`).
- Catálogo com SHA-256 de cada artefato, sem modificar os originais.

Saída: árvore de artefatos + manifesto (`artifacts.json`).

Referência de arquitetura: `ps2-native` (importação por faixa, leitura de ISOs
grandes sem carregar tudo, identificação por serial/BOOT2).

## [B] Análise / Preparação

Entrada: artefatos da etapa A.

Duas trilhas possíveis (decisão aberta, ver ADR-003):

- **Trilha AOT binária** (modelo `ps2-native`/PS2Recomp): descobrir funções e
  destinos de execução no ELF EE, traduzir MIPS R5900 → C++, VU0/VU1 →
  C++/vetorial, IOP → C++. Sem interpretador em produção; lacunas são recusadas.
- **Trilha por código-fonte** (decompilação do R&C): usar o código C/C++
  decompilado do jogo como lógica, casado com os assets extraídos da ISO da
  versão correspondente. Os ports existentes (Windows/Linux/iOS) servem de
  referência de adaptação.

Saída: código C/C++ do jogo + IR/manifesto de funções preparadas.

## [C] Camada de jogo / port

Substitui os serviços do PS2 por um contrato de plataforma portátil:

| Serviço PS2 | Contrato no port | Implementação 360 |
|---|---|---|
| GS (rasterizador) | API de renderização | Xenos (`gpu.h` do xsdk / D3D) |
| VU1 (geometria) | pipeline de vértices | VMX128 / shaders |
| SPU2 (áudio) | API de áudio | áudio do xsdk |
| Pad / memcard | API de input/save | XInput, arquivos |
| Filesystem CDVD | API de arquivos | `game:` / HDD / USB |
| Memória EE (32 MB) | alocador e mapa | 512 MB unificados |

Essa camada permite compilar o mesmo jogo no PC (para testes) e no 360 (para o
produto final).

## [D] Build 360

- Compilador: `powerpc-xsdk-elf-gcc` (GCC 15) via xsdk, big-endian.
- Link: `xsdk.ld`, imagem fixa em `0x82000000`.
- Empacotamento: `tools/elf2xex.py` → XEX2 não assinado, não comprimido.
- Execução: dashboard RGH/JTAG (ex.: Aurora) com FTP.

## Contratos entre estágios

1. A → B: manifesto de artefatos verificados por hash.
2. B → C: código nativo + tabela de entradas/símbolos.
3. C → D: projeto CMake/Ninja com alvo PowerPC + assets do jogo.
4. D: saída `default.xex` + pasta de assets.

## Pontos de validação

- Comparação de frames/estado entre PS2 emulada, port no PC e 360.
- Testes unitários por estágio; testes no console por marco do roadmap.
