# Plataforma Xbox 360 (fatos consolidados)

Fontes: `SOURCES.md` (S01, S02, S03, S04, S07, S08). Tudo abaixo está documentado
nas referências; o que é inferência aparece marcado.

## Hardware

- **CPU Xenon**: PowerPC **big-endian**, 3 núcleos com 2 threads de hardware cada,
  execução in-order, com extensões VMX128 (AltiVec estendido).
- **GPU Xenos**: shaders unificados, memória eDRAM no die auxiliar, com taxa de
  preenchimento alta.
- **Memória**: 512 MB GDDR3 unificada entre CPU e GPU (compartilhada).
- **Armazenamento**: HDD, USB, DVD, memory units.

## Software

- **XEX/XEX2**: formato do executável. Títulos retail são assinados (RSA) e
  normalmente comprimidos (LZX). Consoles RGH/JTAG aceitam executáveis **não
  assinados**.
- **xboxkrnl**: kernel exportado para o título (imports por ordinal).
- **XAM**: serviços do sistema (perfil, saves, UI, input, sockets).
- **XSS**: sistema operacional do console.

## SDK homebrew (xsdk)

- Toolchain: GCC 15 + binutils + newlib para `powerpc-xsdk-elf`, `--with-cpu=cell`,
  sem AltiVec que o Xenon não tem.
- Runtime C++23 com exceções, threads, atomics, chrono, filesystem.
- XEX2 gerado por `tools/elf2xex.py`: imports por ordinal, páginas de zeros
  omitidas, title ID/nome/versão. Limitações: sem LZX, sem ícone, sem assinatura.
- Kernel/XAM com threads nos 6 hardware threads, memória, `game:`, HDD, USB, DVD.
- Camada GPU própria (`include/xsdk/gpu.h`) que escreve os pacotes do processador
  de comandos do Xenos diretamente.

## SDK bare-metal (libxenon)

- Toolchain `devkitxenon` (GCC/newlib/binutils PowerPC, patch VMX128).
- Drivers de hardware: Xenos, som, input, USB, rede (lwIP), ATA/diskio, ISO9660,
  NAND/SMC/GPIO, UART, POST.
- Produz **ELF32** carregado em `0x80000000` e iniciado pelo **Xell**.
- Não gera XEX: nesse caminho o boot é ELF via Xell.

## Implicações para o projeto

1. O alvo RGH/JTAG permite XEX não assinado; não precisamos de assinatura.
2. A CPU do 360 é **big-endian**; o PS2 é **little-endian** → conversão obrigatória.
3. A Xenos é programável por shaders; a GS do PS2 é rasterizador fixo → a
   tradução GS → Xenos é a parte mais complexa do port.
4. O toolchain xsdk gera código PPC big-endian com newlib/libstdc++, o que dá base
   para compilar código C/C++ do jogo no 360.
